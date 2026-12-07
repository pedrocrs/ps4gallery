import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { once } from "node:events";
import { mkdir, mkdtemp, readFile, rename, rm, symlink, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";

const program = process.argv[2] ?? "build/ps4gallery-host";
const jpegPath = process.argv[3];
const mp4Path = process.argv[4];
const temporary = await mkdtemp(join(tmpdir(), "ps4gallery-test-"));
const root = join(temporary, "av_contents");
const base = "http://127.0.0.1:1234";
const png = await readFile("assets/icon0.png");
const jpeg = jpegPath ? await readFile(jpegPath) : null;
const video = mp4Path ? await readFile(mp4Path) : Buffer.concat([
    Buffer.from("0000ftypmp42"), png, Buffer.alloc(128 * 1024, 0x4d),
]);
const sha256 = data => createHash("sha256").update(data).digest("hex");
let server;

async function fixture(relative, data) {
    const file = join(root, relative);
    await mkdir(join(file, ".."), { recursive: true });
    await writeFile(file, data);
    return file;
}

try {
    const original = await fixture("photo/NPXS20001/CUSA08519/062/Foto com acento é.PNG", png);
    const deepPath = ["photo", "NPXS20001", "CUSA08519", "00-f8a20",
        ...Array.from({ length: 12 }, (_, index) => "9d3e-" + index),
        "Foto com acento é.PNG"].join("/");
    const duplicate = Buffer.concat([png, Buffer.alloc(96 * 1024, 0x7a)]);
    await fixture(deepPath, duplicate);
    const second = await fixture(jpeg ? "CUSA09902/captura.jPeG" : "CUSA09902/captura.PNG", jpeg ?? png);
    const invalid = Buffer.from("arquivo sem assinatura de imagem");
    await fixture("CUSA09903/b-foto.png", invalid);
    await fixture("CUSA09903/a-foto.jpg", png);
    await fixture("photo/NPXS20001/CUSA08519/062/ignorar.MP4", Buffer.from("video"));
    const originalVideo = await fixture("video/NPXS20001/CUSA08519/0a2/destaque.MP4", video);
    await fixture("VIDEO/NPXS20001/CUSA09904/aninhada/apenas-video.mp4", video);
    await fixture("video/NPXS20001/CUSA08519/0a2/ignorar.jpg", png);
    await fixture("video/NPXS20001/CUSA08519/0a2/ignorar.webm", video);
    await fixture("thumbnails/video/NPXS20001/CUSA08519/ignorar.mp4", video);
    await fixture("thumbnails/CUSA08519/ignorar.PNG", png);
    await fixture("photo/NPXS20001/CUSA08519/thumbnails/ignorar.PNG", png);
    await writeFile(join(temporary, "externa.png"), png);
    await symlink(join(temporary, "externa.png"), join(root, "CUSA09902/atalho.png"));
    await symlink(temporary, join(root, "CUSA00003"));

    server = spawn(program, [root], { stdio: ["ignore", "pipe", "inherit"] });
    await new Promise((resolve, reject) => {
        const timer = setTimeout(() => reject(new Error("Servidor não iniciou")), 5000);
        server.once("error", error => { clearTimeout(timer); reject(error); });
        server.once("exit", code => { clearTimeout(timer); reject(new Error("Servidor terminou: " + code)); });
        server.stdout.once("data", data => {
            clearTimeout(timer);
            try {
                assert.match(data.toString(), /:1234 \(5 fotos, 2 videos\)/);
                resolve();
            } catch (error) {
                reject(error);
            }
        });
    });

    const page = await fetch(base);
    assert.equal(page.status, 200);
    assert.match(await page.text(), /<title>PS4 Gallery<\/title>/);
    for (const path of ["/gallery.css", "/gallery.js"]) assert.equal((await fetch(base + path)).status, 200);

    const catalog = await (await fetch(base + "/api/gallery")).json();
    assert.deepEqual(catalog, [
        { id: "CUSA08519", photos: [{ id: 0, name: "Foto com acento é.PNG" }, { id: 1, name: "Foto com acento é.PNG" }],
            videos: [{ id: 2, name: "destaque.MP4" }] },
        { id: "CUSA09902", photos: [{ id: 3, name: jpeg ? "captura.jPeG" : "captura.PNG" }], videos: [] },
        { id: "CUSA09903", photos: [{ id: 4, name: "b-foto.png" }, { id: 5, name: "a-foto.jpg" }], videos: [] },
        { id: "CUSA09904", photos: [], videos: [{ id: 6, name: "apenas-video.mp4" }] },
    ]);
    for (const [id, data, mime] of [[0, png, "image/png"], [1, duplicate, "image/png"], [3, jpeg ?? png, jpeg ? "image/jpeg" : "image/png"], [5, png, "image/png"]]) {
        const photo = await fetch(base + "/photo/" + id);
        assert.equal(photo.status, 200);
        assert.equal(Number(photo.headers.get("content-length")), data.length);
        assert.equal(photo.headers.get("content-type"), mime);
        assert.equal(sha256(Buffer.from(await photo.arrayBuffer())), sha256(data));
        const download = await fetch(base + "/download/" + id);
        assert.match(download.headers.get("content-disposition"), /^attachment;.*filename\*=UTF-8''/);
        if (id === 0) assert.match(download.headers.get("content-disposition"), /%C3%A9\.PNG$/);
        assert.equal(sha256(Buffer.from(await download.arrayBuffer())), sha256(data));
        const head = await fetch(base + "/photo/" + id, { method: "HEAD" });
        assert.equal(Number(head.headers.get("content-length")), data.length);
        assert.equal((await head.arrayBuffer()).byteLength, 0);
    }

    const invalidPreview = await fetch(base + "/photo/4");
    assert.equal(invalidPreview.status, 422);
    assert.match(await invalidPreview.text(), /assinatura JPEG ou PNG/);
    const invalidDownload = await fetch(base + "/download/4");
    assert.equal(invalidDownload.headers.get("content-type"), "application/octet-stream");
    assert.deepEqual(Buffer.from(await invalidDownload.arrayBuffer()), invalid);
    const clip = base + "/video/2";
    const full = await fetch(clip);
    assert.equal(full.status, 200);
    assert.equal(full.headers.get("accept-ranges"), "bytes");
    assert.equal(full.headers.get("content-type"), "video/mp4");
    assert.deepEqual(Buffer.from(await full.arrayBuffer()), video);
    const fullHead = await fetch(clip, { method: "HEAD", headers: { Range: "bytes=1-2" } });
    assert.equal(fullHead.status, 200);
    assert.equal(Number(fullHead.headers.get("content-length")), video.length);
    assert.equal((await fullHead.arrayBuffer()).byteLength, 0);

    for (const [value, start, end] of [
        ["bytes=0-15", 0, 15],
        ["bytes=13-", 13, video.length - 1],
        ["bytes=-15", video.length - 15, video.length - 1],
        ["BYTES=0-99999999999999999999999999", 0, video.length - 1],
    ]) {
        const part = await fetch(clip, { headers: { Range: value } });
        assert.equal(part.status, 206);
        assert.equal(part.headers.get("content-range"), "bytes " + start + "-" + end + "/" + video.length);
        assert.deepEqual(Buffer.from(await part.arrayBuffer()), video.subarray(start, end + 1));
    }

    for (const value of ["bytes=" + video.length + "-", "bytes=5-2", "bytes=-0"]) {
        const invalidRange = await fetch(clip, { headers: { Range: value } });
        assert.equal(invalidRange.status, 416);
        assert.equal(invalidRange.headers.get("content-range"), "bytes */" + video.length);
    }

    const multiple = await fetch(clip, { headers: { Range: "bytes=0-1,4-5" } });
    assert.equal(multiple.status, 200);
    assert.deepEqual(Buffer.from(await multiple.arrayBuffer()), video);
    const staleResume = await fetch(clip, { headers: { Range: "bytes=2-4", "If-Range": '"outro"' } });
    assert.equal(staleResume.status, 200);
    assert.deepEqual(Buffer.from(await staleResume.arrayBuffer()), video);

    const [resumed, fullDownload] = await Promise.all([
        fetch(base + "/download/2", { headers: { Range: "bytes=-8" } }),
        fetch(base + "/download/6"),
    ]);
    assert.equal(resumed.status, 206);
    assert.match(resumed.headers.get("content-disposition"), /filename\*=UTF-8''destaque\.MP4/);
    assert.deepEqual(Buffer.from(await resumed.arrayBuffer()), video.subarray(-8));
    assert.equal(sha256(Buffer.from(await fullDownload.arrayBuffer())), sha256(video));
    assert.equal(sha256(await readFile(originalVideo)), sha256(video));
    assert.equal((await fetch(base + "/photo/2")).status, 404);
    assert.equal((await fetch(base + "/video/0")).status, 404);
    assert.equal((await fetch(base + "/photo/99")).status, 404);
    assert.equal((await fetch(base + "/download/%2Fetc%2Fpasswd")).status, 404);
    assert.equal((await fetch(base + "/api/gallery", { method: "POST" })).status, 405);
    assert.equal(sha256(await readFile(original)), sha256(png));
    assert.equal(sha256(await readFile(second)), sha256(jpeg ?? png));
    await rename(second, second + ".backup");
    await symlink(join(temporary, "externa.png"), second);
    assert.equal((await fetch(base + "/download/3")).status, 404);
    console.log("Fotos, vídeos, intervalos HTTP e SHA-256 dos originais verificados.");
} finally {
    if (server && server.exitCode === null && server.pid) {
        const closed = once(server, "close");
        server.kill();
        await closed;
    }
    await rm(temporary, { recursive: true, force: true });
}
