// Run only in the requested private project copy. The separate "tree" operation reads a blank project.
const req = __CLI__.args;
const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
const expectedPages = new Set(req.pages);
let board, pages;
for (let attempt = 0; attempt < 80; attempt++) {
    await eda.dmt_Project.waitForReady();
    const project = await eda.dmt_Project.getCurrentProjectInfo();
    if (project?.friendlyName === req.project) {
        const actualBoards = await eda.dmt_Board.getAllBoardsInfo();
        const actualPages = await eda.dmt_Schematic.getAllSchematicPagesInfo();
        if (actualBoards.length === 1 && actualBoards[0].pcb?.uuid === req.pcb &&
            actualBoards[0].schematic?.uuid === req.schematic && actualPages.length === expectedPages.size &&
            actualPages.every(p => expectedPages.has(p.uuid))) {
            board = actualBoards[0];
            pages = actualPages;
            break;
        }
    }
    await sleep(350);
}
if (!board) throw Error("Requested project or indexed document UUIDs were not loaded: " + req.project);

async function openDocument(id) {
    for (let attempt = 0; attempt < 3; attempt++) {
        const tab = await eda.dmt_EditorControl.openDocument(id);
        if (tab && await eda.dmt_EditorControl.waitForDocumentReady(tab, 20000) &&
            (await eda.dmt_SelectControl.getCurrentDocumentInfo())?.uuid === id) return;
        await sleep(500);
    }
    throw Error("Document not active: " + id);
}
async function readPours() {
    const pours = [];
    for (const border of await eda.pcb_PrimitivePour.getAll()) {
        const solid = await border.getCopperRegion();
        const fills = (solid?.getState_PourFills() || []).map(f => ({fill:f.fill, lineWidth:f.lineWidth, path:f.path?.getSource?.() ?? null}));
        pours.push({id:border.getState_PrimitiveId(), net:border.getState_Net(), layer:border.getState_Layer(), fills});
    }
    return pours;
}
const tree = {board:board.name, schematic:board.schematic.uuid, pcb:board.pcb.uuid,
              pages:pages.map(p => ({name:p.name, uuid:p.uuid}))};
if (req.action === "tree") {
    for (const page of pages) await openDocument(page.uuid);
    await openDocument(board.pcb.uuid);
    return tree;
}
if (req.action === "rebuild") {
    await openDocument(board.pcb.uuid);
    const before = await readPours();
    globalThis.__checkOutput = {};
    const bytes = encode(JSON.stringify(before));
    globalThis.__checkOutput["before-copper.json"] = bytes;
    const rebuilt = await eda.pcb_PrimitivePour.rebuildAllCopperRegions();
    if (!Array.isArray(rebuilt)) throw Error("Unexpected result from rebuilding copper");
    if (!await eda.pcb_Document.save()) throw Error("Private PCB could not be saved");
    return {pcb:board.pcb.uuid, rebuiltGroups:rebuilt.length, saved:true, beforeSize:bytes.length};
}
if (!["schematic", "check"].includes(req.action)) throw Error("Unknown operation");
const states = [];
for (const page of pages) {
    await openDocument(page.uuid);
    const parts = await eda.sch_PrimitiveComponent.getAll("part");
    const wires = await eda.sch_PrimitiveWire.getAll();
    states.push({name:page.name, uuid:page.uuid, parts:parts.length, wires:wires.length});
}
const consistent = await eda.sch_Document.waitForAllDocsConsistent({timeoutMs:90000});
if (consistent?.ok !== true) throw Error("Schematic pages did not become consistent: " + JSON.stringify(consistent));
const errors = [];
let schPassed = true;
for (const page of states) {
    await openDocument(page.uuid);
    const detail = await eda.sch_Drc.check(true, false, true);
    page.strictPassed = await eda.sch_Drc.check(true, false, false);
    if (!Array.isArray(detail) || typeof page.strictPassed !== "boolean") throw Error("Unexpected schematic DRC response");
    if (detail.length) errors.push({activePage:page.name, items:detail});
    if (!page.strictPassed || detail.length) schPassed = false;
}
const result = {pages:states, schematic:tree.schematic, pcb:tree.pcb, schDrc:errors, schPassed, fileSizes:{}};
globalThis.__checkOutput = {};
function encode(value) {
    if (typeof TextEncoder !== "undefined") return new TextEncoder().encode(value);
    const binary = unescape(encodeURIComponent(value));
    return Uint8Array.from(binary, c => c.charCodeAt(0));
}
function save(name, value) {
    if (typeof value !== "string" || !value.length) throw Error("Missing " + name);
    const bytes = encode(value);
    globalThis.__checkOutput[name] = bytes;
    result.fileSizes[name] = bytes.length;
}
save("sch.enet", await eda.sch_Netlist.getNetlist("JLCEDA"));
if (req.action === "schematic") return result;

await openDocument(board.pcb.uuid);
result.pcbDrc = await eda.pcb_Drc.checkDetailed({includeGroups:true});
const components = await eda.pcb_PrimitiveComponent.getAll();
const actualPads = [];
for (const c of components) {
    const pins = await eda.pcb_PrimitiveComponent.getAllPinsByPrimitiveId(c.getState_PrimitiveId());
    const pads = pins.map(p => ({pin:p.getState_PadNumber(), net:p.getState_Net(), layer:p.getState_Layer(),
        x:p.getState_X(), y:p.getState_Y(), rotation:p.getState_Rotation(), pad:p.getState_Pad(),
        hole:p.getState_Hole(), plated:p.getState_Metallization()}));
    actualPads.push({ref:c.getState_Designator(), code:c.getState_SupplierId(), layer:c.getState_Layer(),
        x:c.getState_X(), y:c.getState_Y(), rotation:c.getState_Rotation(), pads});
}
result.components = components.length;
const pours = await readPours();
const byId = new Map();
let pcbScope = false;
const source = await eda.sys_FileManager.getDocumentSource();
for (const line of source.split(/\r?\n/)) {
    const sep = line.indexOf("||");
    if (sep < 0) continue;
    const h = JSON.parse(line.slice(0,sep));
    const body = line.slice(sep+2, line.endsWith("|") ? -1 : undefined);
    if (h.type === "DOCHEAD") pcbScope = JSON.parse(body).docType === "PCB";
    else if (pcbScope && ["POLY","FILL","LINE","ARC","VIA","PAD","REGION","POUR","LAYER_PHYS"].includes(h.type)) {
        const key = JSON.stringify([h.type, h.id]);
        if (body) byId.set(key, {type:h.type, id:h.id, value:JSON.parse(body)});
        else byId.delete(key);
    }
}
const artwork = [...byId.values()];
const vias = (await eda.pcb_PrimitiveVia.getAll()).map(v => ({id:v.getState_PrimitiveId(), net:v.getState_Net(),
    x:v.getState_X(), y:v.getState_Y(), drill:v.getState_HoleDiameter(), diameter:v.getState_Diameter()}));
result.copper = {borders:pours.length, withGeometry:pours.filter(p => p.fills.some(f => f.path?.length)).length,
                 allPhysicalPads:actualPads.reduce((n,c) => n+c.pads.length,0), vias:vias.length};
const apiVias = new Map(vias.map(v => [v.id,v]));
const matched = artwork.filter(a => a.type === "VIA" && apiVias.has(a.id)).map(a => {
    const v = apiVias.get(a.id);
    return {id:a.id, sourceX:a.value.centerX, sourceY:a.value.centerY, apiX:v.x, apiY:v.y,
            deltaMil:Math.hypot(v.x-a.value.centerX,v.y-a.value.centerY)};
});
const edges = artwork.filter(a=>a.type==="POLY" && a.value.polyType==="BOARD_OUTLINE");
result.coordinateCalibration = {matchedViaCount:matched.length,
    maxDeltaMil:matched.length ? Math.max(...matched.map(p=>p.deltaMil)) : null,
    example:matched[0] ?? null, outlineSourceMil:edges.map(e=>e.value.path)};
save("copper-and-pads.json", JSON.stringify({units:{apiPadVia:"mil", sourceLineViaPadPourOutline:"mil",
    pourFillPathSource:"10 mil per unit (0.254 mm)", fillLineWidth:"native raw value; no scale conversion applied",
    stack:"see stack.unit"}, stack:await eda.pcb_Layer.getStackup(), components:actualPads, vias, pours, artwork}));
save("pcb.enet", await eda.pcb_Net.getNetlist("JLCEDA"));
const started = await eda.pcb_Document.startCalculatingRatline();
let status = await eda.pcb_Document.getCalculatingRatlineStatus();
for (let i = 0; status !== "active" && i < 40; i++) {
    await sleep(250);
    status = await eda.pcb_Document.getCalculatingRatlineStatus();
}
if (status !== "active") throw Error("Ratline engine unavailable: " + status + ", start=" + started);
await sleep(1500);
const ratlineItems = [];
let cursor;
const visited = new Set();
do {
    const batch = await eda.pcb_Document.getRatlines({cursor, limit:500});
    ratlineItems.push(...batch.items);
    cursor = batch.hasMore ? batch.nextCursor : undefined;
    if (batch.hasMore && (!cursor || visited.has(cursor))) throw Error("Invalid ratline pagination");
    if (cursor) visited.add(cursor);
} while (cursor);
result.ratlines = ratlineItems.length;
result.ratlineItems = ratlineItems;
return result;
