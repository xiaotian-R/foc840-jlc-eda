/* PMSM 三环 FOC 串口控制台
 * 与固件协议（USART2 115200 8N1）：
 *   遥测: $M,state,fault,pos,target,err,theta,spd_rpm_x10,id_mA,iq_mA,vbus_mV,oc,align\r\n
 *   命令: $P,<counts>\n   设定绝对位置目标（encoded counts，4000 counts = 360° 机械角）
 *         $S\n           保持当前位置（目标 = 当前位置）
 *         $Q\n           立即返回一帧遥测
 *   应答: $A,OK,P,<counts> / $A,OK,S,<counts> / $A,ERR,STATE / $A,ERR,PARSE / $A,ERR,CMD
 */
(function () {
  'use strict';

  const COUNTS_PER_REV = 4000;
  const DEG_PER_COUNT = 360 / COUNTS_PER_REV; // 0.09°/count
  const POS_TARGET_LIMIT = 400000;            // ±100 圈（固件限制）
  const STATE_RUN = 4;
  const SEND_MIN_INTERVAL_MS = 30;            // 轮盘拖动时最小发送间隔

  const STATE_NAMES = [
    '电流校准', '等待母线', '编码器上电', '安全锁存', '位置运行', '故障', '编码器对齐'
  ];
  const FAULT_NAMES = [
    '无', '软件过流', '硬件 Break', '硬件锁存', '编码器 5V 故障', '母线电压异常'
  ];

  const $ = (id) => document.getElementById(id);
  const els = {
    unsupportedBanner: $('unsupportedBanner'),
    baudSelect: $('baudSelect'),
    connectBtn: $('connectBtn'),
    connState: $('connState'),
    connStateText: $('connStateText'),
    dialCanvas: $('dialCanvas'),
    angleBig: $('angleBig'),
    angleSub: $('angleSub'),
    turnsInfo: $('turnsInfo'),
    dragHint: $('dragHint'),
    targetInput: $('targetInput'),
    setTargetBtn: $('setTargetBtn'),
    holdBtn: $('holdBtn'),
    homeBtn: $('homeBtn'),
    cmdStatus: $('cmdStatus'),
    telemetryAge: $('telemetryAge'),
    valAngle: $('valAngle'),
    valCumAngle: $('valCumAngle'),
    valTargetAngle: $('valTargetAngle'),
    valElecAngle: $('valElecAngle'),
    valPosCounts: $('valPosCounts'),
    valTargetCounts: $('valTargetCounts'),
    valPosErr: $('valPosErr'),
    valSpeed: $('valSpeed'),
    valIq: $('valIq'),
    valId: $('valId'),
    valVbus: $('valVbus'),
    valState: $('valState'),
    chartCanvas: $('chartCanvas'),
    logBox: $('logBox'),
    rxStats: $('rxStats')
  };

  /* ----------------------------- 状态 ----------------------------- */

  let port = null;
  let reader = null;
  let writer = null;
  let connected = false;
  let portBaud = 115200;
  let readLoopPromise = null;
  let writeQueue = Promise.resolve();
  let decoder = new TextDecoder();
  let encoder = new TextEncoder();
  let lineBuffer = '';

  function makeEmptyLatest() {
    return {
      state: 0, fault: 0, pos: 0, target: 0, err: 0, theta: 0,
      spd: 0, id: 0, iq: 0, vbus: 0, oc: 0, align: 0,
      rxTime: 0, valid: false
    };
  }
  let latest = makeEmptyLatest();

  let uiTargetCounts = 0;        // 本地目标 counts（轮盘直接操作）
  let displayPosCounts = 0;      // 平滑后的实际位置 counts
  let displayInit = false;
  let lastFrameTs = 0;
  let lastStatusUpdate = 0;

  let dragging = false;
  let dragLastAngle = 0;

  let pendingTargetSend = null;
  let sendTimer = null;
  let lastTargetSendAt = 0;
  let lastUserCommandAt = 0;

  let history = [];              // {t, pos, target}
  let rxCount = 0;
  let rxRateAnchor = 0;
  let rxRateLast = 0;
  let rxRateHz = 0;

  /* ----------------------------- 工具 ----------------------------- */

  function mod(a, n) {
    return ((a % n) + n) % n;
  }

  function nowMs() {
    return performance.now();
  }

  function setCmdStatus(text, color) {
    els.cmdStatus.textContent = text || '';
    els.cmdStatus.style.color = color || '';
  }

  function addLog(text, cls) {
    const time = new Date().toLocaleTimeString('zh-CN', { hour12: false });
    const div = document.createElement('div');
    div.className = 'log-line' + (cls ? ' ' + cls : '');
    div.textContent = '[' + time + '] ' + text;
    els.logBox.appendChild(div);
    while (els.logBox.childElementCount > 120) {
      els.logBox.removeChild(els.logBox.firstElementChild);
    }
    els.logBox.scrollTop = els.logBox.scrollHeight;
  }

  /* --------------------------- 串口连接 --------------------------- */

  function updateConnUI(isConnected) {
    els.connectBtn.textContent = isConnected ? '断开串口' : '连接串口';
    els.connectBtn.classList.toggle('primary', !isConnected);
    els.connectBtn.classList.toggle('danger', isConnected);
    els.connState.className = 'pill ' + (isConnected ? 'online' : 'offline');
    els.connStateText.textContent = isConnected ? ('已连接 · ' + portBaud) : '未连接';
    els.baudSelect.disabled = isConnected;
  }

  function clearTelemetryUI() {
    uiTargetCounts = 0;
    updateTargetInput();
    els.angleBig.textContent = '0.00°';
    els.angleSub.textContent = '机械角度';
    els.turnsInfo.textContent = '';
    const fields = [
      'valAngle', 'valCumAngle', 'valTargetAngle', 'valElecAngle',
      'valPosCounts', 'valTargetCounts', 'valPosErr', 'valSpeed',
      'valIq', 'valId', 'valVbus', 'valState'
    ];
    for (const key of fields) {
      els[key].textContent = '--';
      els[key].classList.remove('bad', 'ok');
      els[key].title = '';
    }
    els.rxStats.textContent = 'RX 0 帧';
    els.telemetryAge.textContent = connected ? '等待数据' : '未连接';
    els.telemetryAge.style.color = '';
  }

  async function connect() {
    if (!('serial' in navigator)) {
      addLog('当前浏览器不支持 Web Serial', 'err');
      return;
    }
    const baud = parseInt(els.baudSelect.value, 10) || 115200;
    let selected = null;
    try {
      selected = await navigator.serial.requestPort();
    } catch (err) {
      if (err && err.name === 'NotFoundError') {
        addLog('未选择串口');
      } else {
        addLog('选择串口失败: ' + (err && err.message ? err.message : err), 'err');
      }
      return;
    }
    try {
      await selected.open({
        baudRate: baud,
        dataBits: 8,
        stopBits: 1,
        parity: 'none',
        flowControl: 'none'
      });
    } catch (err) {
      addLog('打开串口失败: ' + (err && err.message ? err.message : err), 'err');
      return;
    }

    port = selected;
    portBaud = baud;
    connected = true;
    writer = port.writable.getWriter();
    writeQueue = Promise.resolve();
    decoder = new TextDecoder();
    encoder = new TextEncoder();
    lineBuffer = '';
    latest = makeEmptyLatest();
    displayPosCounts = 0;
    displayInit = false;
    history = [];
    rxCount = 0;
    rxRateAnchor = 0;
    rxRateHz = 0;
    rxRateLast = nowMs();
    pendingTargetSend = null;
    if (sendTimer) {
      clearTimeout(sendTimer);
      sendTimer = null;
    }
    lastTargetSendAt = 0;
    lastUserCommandAt = 0;
    dragging = false;
    els.dialCanvas.classList.remove('dragging');

    updateConnUI(true);
    clearTelemetryUI();
    addLog('已连接串口 · ' + baud + ' 8N1', 'ok');
    setCmdStatus('正在请求遥测…');

    readLoopPromise = readLoop();
    sendCommand('$Q\n', '请求遥测 $Q');
  }

  async function disconnect() {
    if (!port) return;
    const p = port;
    connected = false;
    pendingTargetSend = null;
    if (sendTimer) {
      clearTimeout(sendTimer);
      sendTimer = null;
    }
    try {
      if (reader) await reader.cancel();
    } catch (err) { /* ignore */ }
    if (readLoopPromise) {
      try { await readLoopPromise; } catch (err) { /* ignore */ }
      readLoopPromise = null;
    }
    try { await writeQueue; } catch (err) { /* ignore */ }
    if (writer) {
      try { writer.releaseLock(); } catch (err) { /* ignore */ }
      writer = null;
    }
    try { await p.close(); } catch (err) { /* ignore */ }
    port = null;
    updateConnUI(false);
    addLog('已断开串口');
    latest = makeEmptyLatest();
    displayInit = false;
    history = [];
    clearTelemetryUI();
    setCmdStatus('');
  }

  async function readLoop() {
    const p = port;
    if (!p || !p.readable) return;
    reader = p.readable.getReader();
    try {
      while (connected) {
        const res = await reader.read();
        if (res.done) break;
        if (res.value && res.value.length) {
          handleText(decoder.decode(res.value, { stream: true }));
        }
      }
    } catch (err) {
      if (connected) {
        addLog('串口读取错误: ' + (err && err.message ? err.message : err), 'err');
      }
    } finally {
      try {
        if (reader) reader.releaseLock();
      } catch (err) { /* ignore */ }
      reader = null;
      if (connected && port === p) {
        // 设备被拔出或串口流意外结束
        connected = false;
        pendingTargetSend = null;
        if (sendTimer) {
          clearTimeout(sendTimer);
          sendTimer = null;
        }
        try { await writeQueue; } catch (err) { /* ignore */ }
        try {
          if (writer) writer.releaseLock();
        } catch (err) { /* ignore */ }
        writer = null;
        try { await p.close(); } catch (err) { /* ignore */ }
        port = null;
        updateConnUI(false);
        addLog('串口连接已断开', 'err');
        latest = makeEmptyLatest();
        displayInit = false;
        history = [];
        clearTelemetryUI();
        setCmdStatus('');
      }
    }
  }

  function sendCommand(cmd, label) {
    if (!connected || !writer) {
      setCmdStatus('未连接串口，命令未发送', 'var(--accent)');
      return false;
    }
    if (label) setCmdStatus('发送: ' + label);
    writeQueue = writeQueue.then(() => {
      if (!connected || !writer) return;
      return writer.write(encoder.encode(cmd));
    }).catch((err) => {
      addLog('发送失败: ' + (err && err.message ? err.message : err), 'err');
      setCmdStatus('发送失败', 'var(--red)');
    });
    return true;
  }

  /* --------------------------- 数据解析 --------------------------- */

  function handleText(text) {
    lineBuffer += text;
    let idx;
    while ((idx = lineBuffer.indexOf('\n')) >= 0) {
      let line = lineBuffer.slice(0, idx);
      lineBuffer = lineBuffer.slice(idx + 1);
      line = line.trim();
      if (line.length) handleLine(line);
    }
    if (lineBuffer.length > 8192) lineBuffer = '';
  }

  function handleLine(line) {
    if (line.startsWith('$M,')) {
      handleTelemetry(line.split(','));
      return;
    }
    if (line.startsWith('$A,')) {
      handleAck(line);
      return;
    }
    // 固件的人读状态行以 [ 开头（1 Hz），不刷入日志避免淹没命令记录
    if (!line.startsWith('[')) {
      addLog('← ' + line);
    }
  }

  function handleTelemetry(parts) {
    if (parts.length < 13) return;
    const nums = new Array(12);
    for (let i = 0; i < 12; i++) {
      const v = Number(parts[i + 1]);
      if (!Number.isFinite(v)) return;
      nums[i] = v;
    }
    const now = nowMs();
    const msg = {
      state: nums[0], fault: nums[1], pos: nums[2], target: nums[3],
      err: nums[4], theta: nums[5], spd: nums[6], id: nums[7],
      iq: nums[8], vbus: nums[9], oc: nums[10], align: nums[11],
      rxTime: now, valid: true
    };
    latest = msg;
    rxCount++;

    // 非拖动且近期没有本地目标命令时，目标值跟随固件实际目标
    if (!dragging && pendingTargetSend === null &&
        (lastUserCommandAt === 0 || (now - lastUserCommandAt) > 400)) {
      if (lastUserCommandAt === 0 || Math.abs(uiTargetCounts - msg.target) > 0.001) {
        uiTargetCounts = msg.target;
        updateTargetInput();
      }
    }

    history.push({ t: now, pos: msg.pos, target: msg.target });
    const cutoff = now - 15000;
    while (history.length && history[0].t < cutoff) history.shift();

    updateTelemetryDom(msg);
  }

  function handleAck(line) {
    const cls = line.startsWith('$A,OK') ? 'ok' : 'err';
    addLog('← ' + line, cls);
    if (line.startsWith('$A,OK,P,')) {
      const v = Number(line.slice(8));
      setCmdStatus('已确认目标: ' + (Number.isFinite(v) ? v : '?') + ' counts', 'var(--green)');
    } else if (line.startsWith('$A,OK,S,')) {
      const v = Number(line.slice(8));
      setCmdStatus('已保持当前位置: ' + (Number.isFinite(v) ? v : '?') + ' counts', 'var(--green)');
    } else if (line.startsWith('$A,ERR,')) {
      const code = line.slice(7);
      let msg = '未知错误';
      if (code === 'STATE') msg = '电机未处于位置运行(RUN)状态，目标被拒绝';
      else if (code === 'PARSE') msg = '目标数值解析失败';
      else if (code === 'CMD') msg = '未知命令或格式错误';
      setCmdStatus('错误 ' + code + ' · ' + msg, 'var(--red)');
    } else {
      setCmdStatus('已确认: ' + line, 'var(--green)');
    }
  }

  function formatCumDeg(counts) {
    const deg = counts * DEG_PER_COUNT;
    return (deg >= 0 ? '+' : '') + deg.toFixed(2) + '°';
  }

  function updateTelemetryDom(m) {
    const posDeg = mod(m.pos * DEG_PER_COUNT, 360);
    const cumDeg = m.pos * DEG_PER_COUNT;
    const tgtDeg = mod(m.target * DEG_PER_COUNT, 360);
    const elecDeg = mod((m.theta / 4294967296) * 360, 360);

    els.angleBig.textContent = posDeg.toFixed(2) + '°';
    els.angleSub.textContent = '机械角度 · ' + m.pos + ' counts';
    els.turnsInfo.textContent =
      (m.pos / COUNTS_PER_REV).toFixed(2) + ' 圈 / 累计 ' + formatCumDeg(m.pos);

    els.valAngle.textContent = posDeg.toFixed(2) + '°';
    els.valCumAngle.textContent = formatCumDeg(m.pos);
    els.valTargetAngle.textContent = tgtDeg.toFixed(2) + '°';
    els.valElecAngle.textContent = elecDeg.toFixed(1) + '°';
    els.valPosCounts.textContent = String(m.pos);
    els.valTargetCounts.textContent = String(m.target);
    els.valPosErr.textContent = (m.err > 0 ? '+' : '') + String(m.err);
    els.valSpeed.textContent = (m.spd / 10).toFixed(1) + ' rpm';
    els.valIq.textContent = (m.iq / 1000).toFixed(2) + ' A';
    els.valId.textContent = (m.id / 1000).toFixed(2) + ' A';
    els.valVbus.textContent = (m.vbus / 1000).toFixed(2) + ' V';

    const stName = STATE_NAMES[m.state] || ('状态' + m.state);
    let stText = m.state + ' ' + stName;
    if (m.fault) {
      stText += ' / ' + (FAULT_NAMES[m.fault] || ('故障' + m.fault));
    }
    if (m.oc) stText += ' · OC ' + m.oc;
    els.valState.textContent = stText;
    els.valState.title = stText;
    const bad = m.fault !== 0 || m.state === 5;
    els.valState.classList.toggle('bad', bad);
    els.valState.classList.toggle('ok', !bad && m.state === STATE_RUN);
  }

  /* --------------------------- 目标控制 --------------------------- */

  function updateTargetInput() {
    if (document.activeElement === els.targetInput) return;
    const deg = mod(uiTargetCounts * DEG_PER_COUNT, 360);
    els.targetInput.value = deg.toFixed(2);
  }

  function canSendPosition() {
    if (!connected || !writer) {
      setCmdStatus('未连接串口，目标未发送', 'var(--accent)');
      return false;
    }
    if (latest.valid && latest.state !== STATE_RUN) {
      const stName = STATE_NAMES[latest.state] || String(latest.state);
      setCmdStatus('当前状态为「' + stName + '」，未发送位置目标', 'var(--accent)');
      return false;
    }
    return true;
  }

  function flushTargetSend() {
    if (sendTimer) {
      clearTimeout(sendTimer);
      sendTimer = null;
    }
    if (pendingTargetSend === null) return;
    const target = pendingTargetSend;
    pendingTargetSend = null;
    if (!canSendPosition()) return;
    const now = nowMs();
    lastTargetSendAt = now;
    lastUserCommandAt = now;
    sendCommand('$P,' + target + '\n', '目标 ' + target + ' counts (' + formatCumDeg(target) + ')');
  }

  function queueTargetSend() {
    if (!connected || !writer) {
      pendingTargetSend = null;
      canSendPosition();
      return;
    }
    if (latest.valid && latest.state !== STATE_RUN) {
      pendingTargetSend = null;
      canSendPosition();
      return;
    }
    pendingTargetSend = Math.round(uiTargetCounts);
    const now = nowMs();
    if (now - lastTargetSendAt >= SEND_MIN_INTERVAL_MS) {
      flushTargetSend();
    } else if (!sendTimer) {
      sendTimer = setTimeout(() => {
        sendTimer = null;
        flushTargetSend();
      }, Math.max(1, SEND_MIN_INTERVAL_MS - (now - lastTargetSendAt)));
    }
  }

  function setTargetCounts(counts, send) {
    const clamped = Math.max(-POS_TARGET_LIMIT, Math.min(POS_TARGET_LIMIT, counts));
    uiTargetCounts = clamped;
    updateTargetInput();
    if (send !== false) queueTargetSend();
  }

  function targetFromAngleDeg(deg) {
    const normDeg = mod(deg, 360);
    const targetMod = normDeg / DEG_PER_COUNT; // 0..4000
    const ref = latest.valid ? latest.pos : uiTargetCounts;
    const curMod = mod(ref, COUNTS_PER_REV);
    let delta = targetMod - curMod;
    delta = mod(delta + COUNTS_PER_REV / 2, COUNTS_PER_REV) - COUNTS_PER_REV / 2;
    return Math.round(ref + delta);
  }

  /* --------------------------- 轮盘交互 --------------------------- */

  function pointerAngle(evt) {
    const rect = els.dialCanvas.getBoundingClientRect();
    const cx = rect.left + rect.width / 2;
    const cy = rect.top + rect.height / 2;
    const dx = evt.clientX - cx;
    const dy = evt.clientY - cy;
    return {
      angle: Math.atan2(dx, -dy), // 0 在正上方，顺时针为正
      dist: Math.hypot(dx, dy),
      minR: Math.min(rect.width, rect.height) * 0.08
    };
  }

  function onPointerDown(evt) {
    if (evt.button !== 0 && evt.pointerType === 'mouse') return;
    evt.preventDefault();
    const info = pointerAngle(evt);
    dragging = true;
    dragLastAngle = info.angle;
    els.dialCanvas.classList.add('dragging');
    try {
      els.dialCanvas.setPointerCapture(evt.pointerId);
    } catch (err) { /* ignore */ }
  }

  function onPointerMove(evt) {
    if (!dragging) return;
    evt.preventDefault();
    const info = pointerAngle(evt);
    if (info.dist < info.minR) {
      // 太靠近圆心时角度变化不稳定，只更新参考角
      dragLastAngle = info.angle;
      return;
    }
    let delta = info.angle - dragLastAngle;
    while (delta > Math.PI) delta -= Math.PI * 2;
    while (delta < -Math.PI) delta += Math.PI * 2;
    dragLastAngle = info.angle;
    if (Math.abs(delta) < 1e-5) return;
    const deltaCounts = (delta / (Math.PI * 2)) * COUNTS_PER_REV;
    setTargetCounts(uiTargetCounts + deltaCounts);
  }

  function onPointerUp(evt) {
    if (!dragging) return;
    dragging = false;
    els.dialCanvas.classList.remove('dragging');
    try {
      els.dialCanvas.releasePointerCapture(evt.pointerId);
    } catch (err) { /* ignore */ }
    if (pendingTargetSend !== null) flushTargetSend();
  }

  function onWheel(evt) {
    evt.preventDefault();
    let dy = evt.deltaY;
    if (evt.deltaMode === 1) dy *= 16;
    else if (evt.deltaMode === 2) dy *= 100;
    const degDelta = -dy * 0.1; // 向上滚 = 顺时针（角度增大）
    if (Math.abs(degDelta) < 1e-4) return;
    setTargetCounts(uiTargetCounts + degDelta / DEG_PER_COUNT);
  }

  /* --------------------------- Canvas 绘制 --------------------------- */

  function prepareCanvas(canvas) {
    const dpr = window.devicePixelRatio || 1;
    const rect = canvas.getBoundingClientRect();
    const w = Math.max(1, rect.width);
    const h = Math.max(1, rect.height);
    const bw = Math.max(1, Math.round(w * dpr));
    const bh = Math.max(1, Math.round(h * dpr));
    if (canvas.width !== bw || canvas.height !== bh) {
      canvas.width = bw;
      canvas.height = bh;
    }
    const ctx = canvas.getContext('2d');
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    return { ctx, w, h };
  }

  function drawArc(ctx, cx, cy, r, startDeg, endDeg, color, width) {
    if (endDeg <= 0.01 || Math.abs(endDeg - startDeg) < 0.01) return;
    const a0 = (startDeg - 90) * Math.PI / 180;
    const a1 = (endDeg - 90) * Math.PI / 180;
    ctx.beginPath();
    ctx.arc(cx, cy, r, a0, a1, false);
    ctx.strokeStyle = color;
    ctx.lineWidth = width;
    ctx.lineCap = 'round';
    ctx.stroke();
  }

  function drawDial() {
    const { ctx, w, h } = prepareCanvas(els.dialCanvas);
    ctx.clearRect(0, 0, w, h);
    if (w < 60 || h < 60) return;

    const cx = w / 2;
    const cy = h / 2;
    const R = Math.min(w, h) * 0.36;
    const outerR = R * 1.085;
    const hasData = latest.valid;
    const curDeg = hasData ? mod(displayPosCounts * DEG_PER_COUNT, 360) : 0;
    const tgtDeg = mod(uiTargetCounts * DEG_PER_COUNT, 360);

    // 表盘底座
    const bg = ctx.createRadialGradient(cx, cy, R * 0.1, cx, cy, outerR + R * 0.06);
    bg.addColorStop(0, 'rgba(20, 35, 52, 0.96)');
    bg.addColorStop(0.72, 'rgba(11, 20, 31, 0.98)');
    bg.addColorStop(1, 'rgba(7, 13, 20, 0.15)');
    ctx.beginPath();
    ctx.arc(cx, cy, outerR + R * 0.04, 0, Math.PI * 2);
    ctx.fillStyle = bg;
    ctx.fill();

    // 外圈
    ctx.beginPath();
    ctx.arc(cx, cy, outerR, 0, Math.PI * 2);
    ctx.strokeStyle = 'rgba(79, 209, 255, 0.22)';
    ctx.lineWidth = Math.max(1.5, R * 0.012);
    ctx.stroke();

    // 参考圆环
    ctx.beginPath();
    ctx.arc(cx, cy, R * 0.64, 0, Math.PI * 2);
    ctx.strokeStyle = 'rgba(80, 110, 140, 0.14)';
    ctx.lineWidth = 1;
    ctx.stroke();

    // 刻度与数字
    const majorLen = R * 0.085;
    const minorLen = R * 0.045;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    for (let deg = 0; deg < 360; deg += 5) {
      const a = deg * Math.PI / 180;
      const s = Math.sin(a);
      const c = Math.cos(a);
      const major = (deg % 30) === 0;
      const mid = (deg % 10) === 0;
      const len = major ? majorLen : (mid ? minorLen * 1.45 : minorLen);
      ctx.beginPath();
      ctx.moveTo(cx + s * R, cy - c * R);
      ctx.lineTo(cx + s * (R - len), cy - c * (R - len));
      ctx.lineWidth = major ? Math.max(2, R * 0.014) : 1.2;
      ctx.strokeStyle = major ? 'rgba(214, 230, 247, 0.78)'
        : (mid ? 'rgba(150, 175, 200, 0.5)' : 'rgba(100, 125, 150, 0.35)');
      ctx.stroke();
      if (major) {
        const lr = R * 1.155;
        const lx = cx + s * lr;
        const ly = cy - c * lr;
        ctx.font = Math.max(10, Math.round(R * 0.068)) + 'px ui-monospace, Consolas, monospace';
        ctx.fillStyle = deg === 0 ? 'rgba(255, 200, 120, 0.95)' : 'rgba(150, 173, 198, 0.85)';
        ctx.fillText(String(deg), lx, ly);
      }
    }

    // 外环进度条：橙色 = 实际角度，青色 = 目标角度
    const arcR = R * 1.04;
    const arcW = Math.max(3, R * 0.028);
    ctx.beginPath();
    ctx.arc(cx, cy, arcR, 0, Math.PI * 2);
    ctx.strokeStyle = 'rgba(70, 95, 120, 0.22)';
    ctx.lineWidth = arcW;
    ctx.stroke();
    if (hasData) {
      drawArc(ctx, cx, cy, arcR, 0, curDeg, 'rgba(255, 180, 84, 0.9)', arcW);
    }
    drawArc(ctx, cx, cy, arcR, 0, tgtDeg, 'rgba(79, 209, 255, 0.7)', Math.max(2, arcW * 0.65));

    // 目标指针（青色虚线 + 圆环手柄）
    const tgtA = tgtDeg * Math.PI / 180;
    const ts = Math.sin(tgtA);
    const tc = Math.cos(tgtA);
    ctx.save();
    ctx.setLineDash([R * 0.045, R * 0.032]);
    ctx.beginPath();
    ctx.moveTo(cx + ts * R * 0.38, cy - tc * R * 0.38);
    ctx.lineTo(cx + ts * R * 0.85, cy - tc * R * 0.85);
    ctx.strokeStyle = 'rgba(79, 209, 255, 0.95)';
    ctx.lineWidth = Math.max(2, R * 0.017);
    ctx.lineCap = 'round';
    ctx.stroke();
    ctx.restore();

    const knobR = R * 0.9;
    const kx = cx + ts * knobR;
    const ky = cy - tc * knobR;
    const knobSize = Math.max(6, R * 0.052);
    ctx.beginPath();
    ctx.arc(kx, ky, knobSize, 0, Math.PI * 2);
    ctx.fillStyle = 'rgba(7, 20, 30, 0.92)';
    ctx.fill();
    ctx.lineWidth = Math.max(2, R * 0.017);
    ctx.strokeStyle = '#4fd1ff';
    ctx.stroke();
    ctx.beginPath();
    ctx.arc(kx, ky, Math.max(2.5, knobSize * 0.34), 0, Math.PI * 2);
    ctx.fillStyle = '#4fd1ff';
    ctx.fill();

    // 实际指针（橙色）
    const curA = curDeg * Math.PI / 180;
    const cs = Math.sin(curA);
    const cc = Math.cos(curA);
    const tipR = R * 0.84;
    ctx.beginPath();
    ctx.moveTo(cx + cs * R * 0.38, cy - cc * R * 0.38);
    ctx.lineTo(cx + cs * tipR, cy - cc * tipR);
    ctx.strokeStyle = hasData ? '#ffb454' : 'rgba(255, 180, 84, 0.35)';
    ctx.lineWidth = Math.max(4, R * 0.032);
    ctx.lineCap = 'round';
    if (hasData) {
      ctx.shadowColor = 'rgba(255, 180, 84, 0.5)';
      ctx.shadowBlur = 12;
    }
    ctx.stroke();
    ctx.shadowBlur = 0;

    if (hasData) {
      const baseX = cx + cs * tipR;
      const baseY = cy - cc * tipR;
      const px = Math.cos(curA);
      const py = Math.sin(curA);
      const wing = R * 0.045;
      const tipLen = R * 0.085;
      ctx.beginPath();
      ctx.moveTo(baseX + cs * tipLen, baseY - cc * tipLen);
      ctx.lineTo(baseX + px * wing, baseY + py * wing);
      ctx.lineTo(baseX - px * wing, baseY - py * wing);
      ctx.closePath();
      ctx.fillStyle = '#ffb454';
      ctx.fill();
    }

    // 中心盖与轮盘抓取区域
    const capR = R * 0.40;
    const cap = ctx.createRadialGradient(cx, cy, capR * 0.1, cx, cy, capR);
    cap.addColorStop(0, 'rgba(18, 32, 48, 0.99)');
    cap.addColorStop(1, 'rgba(8, 15, 24, 0.99)');
    ctx.beginPath();
    ctx.arc(cx, cy, capR, 0, Math.PI * 2);
    ctx.fillStyle = cap;
    ctx.fill();
    ctx.strokeStyle = dragging ? 'rgba(79, 209, 255, 0.75)' : 'rgba(90, 120, 150, 0.45)';
    ctx.lineWidth = Math.max(1.5, R * 0.015);
    ctx.stroke();
    ctx.beginPath();
    ctx.arc(cx, cy, capR * 0.9, 0, Math.PI * 2);
    ctx.strokeStyle = 'rgba(79, 209, 255, 0.14)';
    ctx.lineWidth = 1;
    ctx.stroke();
  }

  function drawChart(now) {
    const { ctx, w, h } = prepareCanvas(els.chartCanvas);
    ctx.clearRect(0, 0, w, h);
    if (w < 40 || h < 30) return;

    const padL = 54;
    const padR = 12;
    const padT = 12;
    const padB = 22;
    const plotW = Math.max(10, w - padL - padR);
    const plotH = Math.max(10, h - padT - padB);

    ctx.font = '11px ui-monospace, Consolas, monospace';
    if (history.length < 2) {
      ctx.fillStyle = 'rgba(132, 151, 173, 0.8)';
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText(connected ? '等待遥测数据…' : '连接串口后显示位置曲线', w / 2, h / 2);
      return;
    }

    const windowMs = 15000;
    const t0 = now - windowMs;
    let minV = Infinity;
    let maxV = -Infinity;
    for (const p of history) {
      if (p.pos < minV) minV = p.pos;
      if (p.pos > maxV) maxV = p.pos;
      if (p.target < minV) minV = p.target;
      if (p.target > maxV) maxV = p.target;
    }
    if (!Number.isFinite(minV)) {
      minV = 0;
      maxV = 1;
    }
    if (maxV - minV < 20) {
      const mid = (maxV + minV) / 2;
      minV = mid - 10;
      maxV = mid + 10;
    }
    const padV = (maxV - minV) * 0.12;
    minV -= padV;
    maxV += padV;

    const xOf = (t) => padL + Math.max(0, Math.min(1, (t - t0) / windowMs)) * plotW;
    const yOf = (v) => padT + (1 - (v - minV) / (maxV - minV)) * plotH;

    // 横向网格与 counts 刻度
    ctx.lineWidth = 1;
    ctx.textAlign = 'right';
    ctx.textBaseline = 'middle';
    for (let i = 0; i <= 4; i++) {
      const v = minV + (maxV - minV) * i / 4;
      const y = yOf(v);
      ctx.beginPath();
      ctx.moveTo(padL, y);
      ctx.lineTo(w - padR, y);
      ctx.strokeStyle = 'rgba(70, 95, 120, 0.18)';
      ctx.stroke();
      ctx.fillStyle = 'rgba(132, 151, 173, 0.85)';
      ctx.fillText(String(Math.round(v)), padL - 7, y);
    }

    // 纵向时间网格
    ctx.textAlign = 'center';
    ctx.textBaseline = 'top';
    for (let s = 15; s >= 0; s -= 3) {
      const x = padL + (1 - s / 15) * plotW;
      ctx.beginPath();
      ctx.moveTo(x, padT);
      ctx.lineTo(x, padT + plotH);
      ctx.strokeStyle = 'rgba(70, 95, 120, 0.10)';
      ctx.stroke();
      ctx.fillStyle = 'rgba(132, 151, 173, 0.65)';
      ctx.fillText(s === 0 ? '现在' : ('-' + s + 's'), x, padT + plotH + 5);
    }

    const plotSeries = (key, color, width) => {
      ctx.beginPath();
      let started = false;
      for (const p of history) {
        const x = xOf(p.t);
        const y = yOf(p[key]);
        if (!started) {
          ctx.moveTo(x, y);
          started = true;
        } else {
          ctx.lineTo(x, y);
        }
      }
      ctx.strokeStyle = color;
      ctx.lineWidth = width;
      ctx.lineJoin = 'round';
      ctx.lineCap = 'round';
      ctx.stroke();
    };
    plotSeries('target', 'rgba(79, 209, 255, 0.75)', 1.6);
    plotSeries('pos', 'rgba(255, 180, 84, 0.95)', 2.0);

    const last = history[history.length - 1];
    if (last) {
      const x = xOf(last.t);
      const y = yOf(last.pos);
      ctx.beginPath();
      ctx.arc(x, y, 3, 0, Math.PI * 2);
      ctx.fillStyle = '#ffb454';
      ctx.fill();
    }
  }

  /* --------------------------- 动画与状态 --------------------------- */

  function updateStatusUI(now) {
    if (now - lastStatusUpdate < 100) return;
    lastStatusUpdate = now;

    if (now - rxRateLast >= 1000) {
      rxRateHz = rxCount - rxRateAnchor;
      rxRateAnchor = rxCount;
      rxRateLast = now;
    }
    els.rxStats.textContent = 'RX ' + rxCount + ' 帧 · ' + rxRateHz.toFixed(0) + ' Hz';

    if (!connected) {
      els.telemetryAge.textContent = '未连接';
      els.telemetryAge.style.color = '';
      return;
    }
    if (!latest.valid) {
      els.telemetryAge.textContent = '等待遥测…';
      els.telemetryAge.style.color = '';
      return;
    }
    const age = now - latest.rxTime;
    if (age < 500) {
      els.telemetryAge.textContent = '数据正常 · ' + Math.max(0, Math.round(age)) + ' ms 前';
      els.telemetryAge.style.color = 'var(--green)';
    } else if (age < 2000) {
      els.telemetryAge.textContent = '遥测延迟 ' + Math.round(age) + ' ms';
      els.telemetryAge.style.color = 'var(--accent)';
    } else {
      els.telemetryAge.textContent = '遥测超时';
      els.telemetryAge.style.color = 'var(--red)';
    }
  }

  function animate(ts) {
    const dt = lastFrameTs ? Math.min(0.1, (ts - lastFrameTs) / 1000) : 0.016;
    lastFrameTs = ts;
    if (latest.valid) {
      if (!displayInit) {
        displayPosCounts = latest.pos;
        displayInit = true;
      }
      const alpha = 1 - Math.exp(-dt * 22);
      displayPosCounts += (latest.pos - displayPosCounts) * alpha;
      if (Math.abs(latest.pos - displayPosCounts) < 0.01) {
        displayPosCounts = latest.pos;
      }
    }
    drawDial();
    drawChart(ts);
    updateStatusUI(ts);
    requestAnimationFrame(animate);
  }

  /* ----------------------------- 绑定事件 ----------------------------- */

  els.connectBtn.addEventListener('click', async () => {
    if (connected) await disconnect();
    else await connect();
  });

  els.dialCanvas.addEventListener('pointerdown', onPointerDown);
  els.dialCanvas.addEventListener('pointermove', onPointerMove);
  els.dialCanvas.addEventListener('pointerup', onPointerUp);
  els.dialCanvas.addEventListener('pointercancel', onPointerUp);
  els.dialCanvas.addEventListener('wheel', onWheel, { passive: false });
  els.dialCanvas.addEventListener('contextmenu', (e) => e.preventDefault());

  document.querySelectorAll('.btn.step').forEach((btn) => {
    btn.addEventListener('click', () => {
      const deg = Number(btn.dataset.step);
      if (!Number.isFinite(deg)) return;
      setTargetCounts(Math.round(uiTargetCounts + deg / DEG_PER_COUNT));
    });
  });

  els.holdBtn.addEventListener('click', () => {
    if (!latest.valid) {
      setCmdStatus('尚无遥测数据，无法保持当前位置', 'var(--accent)');
      return;
    }
    setTargetCounts(latest.pos);
  });

  els.homeBtn.addEventListener('click', () => {
    setTargetCounts(0);
  });

  function applyInputTarget() {
    const deg = Number(els.targetInput.value);
    if (!Number.isFinite(deg)) {
      setCmdStatus('请输入有效的角度数值', 'var(--red)');
      return;
    }
    els.targetInput.blur();
    const target = targetFromAngleDeg(deg);
    updateTargetInput();
    setTargetCounts(target);
  }

  els.setTargetBtn.addEventListener('click', applyInputTarget);
  els.targetInput.addEventListener('keydown', (e) => {
    if (e.key === 'Enter') {
      e.preventDefault();
      applyInputTarget();
    }
  });

  if ('serial' in navigator) {
    navigator.serial.addEventListener('disconnect', (e) => {
      if (port && e.target === port) {
        addLog('串口设备已断开', 'err');
        disconnect();
      }
    });
  } else {
    els.unsupportedBanner.classList.remove('hidden');
    els.connectBtn.disabled = true;
    els.connectBtn.title = '需要支持 Web Serial 的桌面版 Chrome / Edge';
  }

  /* ----------------------------- 初始化 ----------------------------- */

  updateConnUI(false);
  clearTelemetryUI();
  rxRateLast = nowMs();
  requestAnimationFrame(animate);
})();
