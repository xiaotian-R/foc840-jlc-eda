const expectedName = __CLI__.args.name;
let project;
for (let attempt = 0; attempt < 100; attempt++) {
    await eda.dmt_Project.waitForReady();
    project = await eda.dmt_Project.getCurrentProjectInfo();
    if (project?.friendlyName === expectedName) break;
    await new Promise(resolve => setTimeout(resolve, 300));
}
if (project?.friendlyName !== expectedName) throw Error("The new project was not loaded");
// Poll the whole tree: current project metadata may become ready before its documents.
let boards, pcbs, schematics, pages;
for (let attempt = 0; attempt < 35; attempt++) {
    [boards, pcbs, schematics, pages] = await Promise.all([
        eda.dmt_Board.getAllBoardsInfo(), eda.dmt_Pcb.getAllPcbsInfo(),
        eda.dmt_Schematic.getAllSchematicsInfo(), eda.dmt_Schematic.getAllSchematicPagesInfo()
    ]);
    if (boards.length && pcbs.length && schematics.length && pages.length) break;
    await new Promise(resolve => setTimeout(resolve, 350));
}
if (boards.length > 1 || pcbs.length > 1 || schematics.length > 1) throw Error("Ambiguous initial document tree");
let board = boards[0]?.name;
const sch = schematics[0]?.uuid || await eda.dmt_Schematic.createSchematic(board);
if (!sch || !await eda.dmt_Project.waitForReady()) throw Error("Schematic creation failed");
const pcb = pcbs[0]?.uuid || await eda.dmt_Pcb.createPcb(board);
if (!pcb || !await eda.dmt_Project.waitForReady()) throw Error("PCB creation failed");
if (!board) board = await eda.dmt_Board.createBoard(sch, pcb);
if (!board || !await eda.dmt_Project.waitForReady()) throw Error("Board association failed");
pages = await eda.dmt_Schematic.getAllSchematicPagesInfo();
if (!pages.length) {
    const page = await eda.dmt_Schematic.createSchematicPage(sch);
    if (!page || !await eda.dmt_Project.waitForReady()) throw Error("Page creation failed");
}
pages = await eda.dmt_Schematic.getAllSchematicPagesInfo();
if (!pages.length) throw Error("New sheet missing");
for (const [id, save] of [[pages[0].uuid, () => eda.sch_Document.save()], [pcb, () => eda.pcb_Document.save()]]) {
    const tab = await eda.dmt_EditorControl.openDocument(id);
    if (!await eda.dmt_EditorControl.waitForDocumentReady(tab, 20000) || !await save()) throw Error("Document save failed");
}
return {boardName: board, pages: pages.map(p => p.name)};
