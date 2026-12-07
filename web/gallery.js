"use strict";

const gallery = document.getElementById("gallery");
const status = document.getElementById("status");
const games = document.getElementById("games");
const media = document.getElementById("media");
const dialog = document.getElementById("video-dialog");
const player = document.getElementById("video-player");
const playerError = document.getElementById("video-error");

player.addEventListener("error", () => {
    if (dialog.open && player.hasAttribute("src")) {
        playerError.textContent = "Não foi possível reproduzir este vídeo. O original está disponível para download.";
        playerError.hidden = false;
    }
});
dialog.addEventListener("close", () => {
    player.pause();
    player.removeAttribute("src");
    player.load();
});

function playVideo(video) {
    document.getElementById("video-title").textContent = video.name;
    playerError.hidden = true;
    player.src = "/video/" + video.id;
    dialog.showModal();
    player.play().catch(() => {
        // Os controles continuam disponíveis se o navegador bloquear a reprodução automática.
    });
}

function captureCard(capture, isVideo) {
    const item = document.createElement("li");
    item.className = "capture";
    if (isVideo) {
        const play = document.createElement("button");
        play.type = "button";
        play.className = "video-preview";
        play.textContent = "Reproduzir vídeo";
        play.setAttribute("aria-label", "Reproduzir vídeo " + capture.name);
        play.addEventListener("click", () => playVideo(capture));
        item.append(play);
    } else {
        const view = document.createElement("a");
        view.href = "/photo/" + capture.id;
        view.target = "_blank";
        view.rel = "noopener";
        view.setAttribute("aria-label", "Abrir " + capture.name);

        const image = document.createElement("img");
        image.alt = capture.name;
        image.loading = "lazy";
        image.decoding = "async";
        image.addEventListener("error", () => {
            const message = document.createElement("span");
            message.className = "preview-error";
            message.textContent = "Prévia indisponível";
            image.replaceWith(message);
        }, { once: true });
        image.src = view.href;
        view.append(image);
        item.append(view);
    }

    const caption = document.createElement("p");
    caption.textContent = capture.name;

    const download = document.createElement("a");
    download.href = "/download/" + capture.id;
    download.download = capture.name;
    download.className = "download";
    download.textContent = "Baixar original";
    item.append(caption, download);
    return item;
}

function gameSection(game, filter, videosUnavailable) {
    const photos = filter === "videos" ? [] : game.photos;
    const videos = filter === "photos" ? [] : game.videos;
    const total = photos.length + videos.length;
    const section = document.createElement("section");
    const heading = document.createElement("h2");
    heading.textContent = game.id;
    section.append(heading);

    if (total === 0) {
        const empty = document.createElement("p");
        if (filter === "videos") {
            empty.textContent = videosUnavailable ? "A pasta de vídeos está indisponível." : "Nenhum vídeo neste jogo.";
        } else {
            empty.textContent = "Nenhuma foto neste jogo.";
        }
        section.append(empty);
        return section;
    }

    const grid = document.createElement("ul");
    grid.className = "grid";
    const more = document.createElement("button");
    more.type = "button";
    more.className = "more";
    more.textContent = "Mostrar mais";
    let shown = 0;
    function appendCaptures() {
        const limit = Math.min(shown + 24, total);
        for (; shown < limit; shown++) {
            const isVideo = shown >= photos.length;
            grid.append(captureCard(isVideo ? videos[shown - photos.length] : photos[shown], isVideo));
        }
        more.hidden = shown === total;
    }
    more.addEventListener("click", appendCaptures);
    section.append(grid, more);
    appendCaptures();
    return section;
}

async function loadGallery() {
    try {
        const response = await fetch("/api/gallery");
        if (response.status === 503) {
            const error = await response.text();
            status.textContent = "O servidor respondeu, mas a pasta de capturas está indisponível. " + error;
            return;
        }
        if (!response.ok) throw new Error(response.status);
        const groups = await response.json();
        const videosUnavailable = response.headers.get("x-video-source") === "unavailable";
        if (groups.length === 0) {
            status.textContent = "Nenhuma captura JPEG, PNG ou MP4 encontrada.";
            return;
        }
        const photos = groups.reduce((sum, group) => sum + group.photos.length, 0);
        const videos = groups.reduce((sum, group) => sum + group.videos.length, 0);
        const photoLabel = photos === 1 ? "1 foto" : photos + " fotos";
        const videoLabel = videos === 1 ? "1 vídeo" : videos + " vídeos";
        status.textContent = photoLabel + " · " + videoLabel;
        for (const group of groups) games.add(new Option(group.id, group.id));
        document.getElementById("filters").hidden = false;
        document.getElementById("game-filter").hidden = groups.length < 2;
        function showGame() {
            gallery.replaceChildren(gameSection(groups[games.selectedIndex], media.value, videosUnavailable));
        }
        games.addEventListener("change", showGame);
        media.addEventListener("change", showGame);
        showGame();
    } catch {
        status.textContent = "Não foi possível carregar as capturas. Atualize a página para tentar novamente.";
    }
}

loadGallery();
