// Run on an active schematic page in the selected working project.
// Pass the approved design and placement with --args; JSON fields are documented in the CLI arguments.
const req = __CLI__.args;
if (!req || typeof req.mpn !== "string" || !/^C[0-9]+$/.test(req.code) ||
    !req.projectName || !req.pageName || !/^[A-Za-z][A-Za-z0-9_]*$/.test(req.ref) ||
    !Number.isFinite(req.x) || !Number.isFinite(req.y)) throw Error("Invalid placement request");
await eda.dmt_Project.waitForReady();
let project, allPages;
for (let attempt = 0; attempt < 60; attempt++) {
    project = await eda.dmt_Project.getCurrentProjectInfo();
    allPages = await eda.dmt_Schematic.getAllSchematicPagesInfo();
    if (project?.friendlyName === req.projectName && allPages?.length) break;
    await new Promise(resolve => setTimeout(resolve, 500));
}
if (project?.friendlyName !== req.projectName) throw Error("Working project did not load: " + req.projectName);
const pages = allPages.filter(p => p.name === req.pageName);
if (pages.length !== 1) throw Error("Schematic page name is missing or ambiguous");
const tab = await eda.dmt_EditorControl.openDocument(pages[0].uuid);
if (!await eda.dmt_EditorControl.waitForDocumentReady(tab, 20000)) throw Error("Page not ready");
if ((await eda.dmt_SelectControl.getCurrentDocumentInfo())?.uuid !== pages[0].uuid) throw Error("Wrong page");
const existing = await eda.sch_PrimitiveComponent.getAll(undefined, true);
if (existing.some(c => c.getState_Designator() === req.ref)) throw Error("Designator already in project");
const lib = await eda.lib_LibrariesList.getSystemLibraryUuid();
if (!lib) throw Error("System library not ready");
const hits = await eda.lib_Device.getByLcscIds(req.code, lib, true);
const matches = [];
for (const hit of Array.isArray(hits) ? hits : (hits ? [hits] : [])) {
    const device = await eda.lib_Device.get(hit.uuid, hit.libraryUuid);
    if (device?.libraryUuid === lib && device.property.supplierId === req.code &&
        device.property.manufacturerId === req.mpn) matches.push(device);
}
if (matches.length !== 1) throw Error("Official device missing or ambiguous");
const device = matches[0];
if (device.association.symbol?.libraryUuid !== lib || device.association.footprint?.libraryUuid !== lib)
    throw Error("Missing official library association");
const placed = await eda.sch_PrimitiveComponent.create({uuid:device.uuid, libraryUuid:lib}, req.x, req.y,
    req.subPartName, req.rotation || 0, false, true, true);
if (!placed) throw Error("Component creation failed");
await placed.setState_Designator(req.ref).done();
if (!await eda.sch_Document.save()) throw Error("Save failed");
return {ref:placed.getState_Designator(), code:req.code, deviceUuid:device.uuid,
    symbolUuid:device.association.symbol.uuid, footprintUuid:device.association.footprint.uuid};

