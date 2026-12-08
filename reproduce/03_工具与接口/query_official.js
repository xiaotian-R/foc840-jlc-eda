const mpn = __CLI__.args.mpn;
let code = __CLI__.args.code;
let lib;
for (let i = 0; i < 30 && !lib; i++) {
    try { lib = await eda.lib_LibrariesList.getSystemLibraryUuid(); }
    catch (err) { if (i === 29) throw err; }
    if (!lib) await new Promise(resolve => setTimeout(resolve, 500));
}
if (!lib) throw Error("Official system library unavailable");
if (!code) {
    const candidates = [];
    for (let page = 1; ; page++) {
        let hits;
        for (let attempt = 0; ; attempt++) {
            try {
                hits = await eda.lib_Device.search(mpn, lib, undefined, undefined, 50, page);
                break;
            } catch (error) {
                if (attempt >= 20 || error?.code !== "DOCUMENT_NOT_READY") throw error;
                await new Promise(resolve => setTimeout(resolve, 750));
            }
        }
        for (const hit of hits) {
            const part = await eda.lib_Device.get(hit.uuid, hit.libraryUuid);
            if (part?.libraryUuid === lib && part.property.manufacturerId === mpn && part.property.supplierId) {
                candidates.push({code:part.property.supplierId, mpn, deviceUuid:part.uuid});
            }
        }
        if (hits.length < 50) break;
    }
    if (candidates.length !== 1) return {status:"selectByCode", candidates};
    code = candidates[0].code;
}
const matches = await eda.lib_Device.getByLcscIds(code, lib, true);
const rows = Array.isArray(matches) ? matches : (matches ? [matches] : []);
const devices = [];
for (const row of rows) {
  const d = await eda.lib_Device.get(row.uuid, row.libraryUuid);
  if (d.libraryUuid === lib && d.property.supplierId === code && (!mpn || d.property.manufacturerId === mpn)) {
    devices.push(d);
  }
}
if (devices.length !== 1) {
  return { status: 'checkDevice', code, matches: devices.map(d => ({ mpn: d.property.manufacturerId, deviceUuid: d.uuid })) };
}

const d = devices[0];
const s = d.association.symbol;
const f = d.association.footprint;
if (!s?.uuid || !f?.uuid || s.libraryUuid !== lib || f.libraryUuid !== lib) {
  throw Error('Missing official symbol or footprint association for ' + code);
}
const [symbol, footprint, symbolSource, footprintSource] = await Promise.all([
  eda.lib_Symbol.get(s.uuid, s.libraryUuid), eda.lib_Footprint.get(f.uuid, f.libraryUuid),
  eda.lib_Symbol.getDocumentSource(s.uuid, s.libraryUuid), eda.lib_Footprint.getDocumentSource(f.uuid, f.libraryUuid)
]);
if (!symbol?.name || !footprint?.name || !symbolSource?.length || !footprintSource?.length) {
  throw Error('Incomplete library data for ' + code);
}
return { status: 'ok', code, mpn: d.property.manufacturerId, manufacturer: d.property.manufacturer,
  deviceUuid: d.uuid, systemLibraryUuid: lib, symbolName: symbol.name, symbolUuid: s.uuid,
  footprintName: footprint.name, footprintUuid: f.uuid, symbolSource, footprintSource };
