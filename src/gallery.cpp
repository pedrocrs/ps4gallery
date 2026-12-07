#include "gallery.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <limits>
#include <memory>
#include <string_view>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <vector>

#include "web_assets.hpp"

namespace {
enum class Media { photo, video };

struct File {
    Media media;
    std::string group;
    std::string name;
    std::vector<std::string> path;
};

bool has_media_extension(std::string name, Media media)
{
    const auto dot = name.rfind('.');
    if (dot == std::string::npos) return false;
    name.erase(0, dot + 1);
    for (auto& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (media == Media::video) return name == "mp4";
    return name == "jpg" || name == "jpeg" || name == "png";
}

bool title_id(const std::string& name)
{
    if (name.size() != 9) return false;
    return std::all_of(name.begin(), name.begin() + 4, [](char c) { return c >= 'A' && c <= 'Z'; })
        && std::all_of(name.begin() + 4, name.end(), [](char c) { return c >= '0' && c <= '9'; });
}

struct CloseDirectory {
    void operator()(DIR* directory) const { closedir(directory); }
};
using Directory = std::unique_ptr<DIR, CloseDirectory>;

struct MediaSource {
    std::string path;
    Directory directory;
};

Directory as_directory(int fd)
{
    DIR* directory = fd >= 0 ? fdopendir(fd) : nullptr;
    if (!directory && fd >= 0) {
        const int failure = errno;
        close(fd);
        errno = failure;
    }
    return Directory(directory);
}

int open_entry(int parent, const std::string& name, const std::string& full_path, int flags)
{
#if defined(PS4) || defined(GALLERY_USE_PATH_OPEN)
    (void)parent;
    (void)name;
    return open(full_path.c_str(), flags);
#else
    (void)full_path;
    return openat(parent, name.c_str(), flags);
#endif
}

bool scan(DIR* directory, const std::string& folder, std::vector<std::string>& path,
        Media media, std::vector<File>& files, std::string& denied)
{
    for (;;) {
        errno = 0;
        const auto* entry = readdir(directory);
        if (!entry) return errno == 0;

        const std::string name = entry->d_name;
        if (name.empty() || name.front() == '.') continue;
        const bool photo_folder = name == "photo" || name == "PHOTO" || name == "screenshots";
        const bool video_folder = name == "video" || name == "VIDEO" || name == "videos";
        const bool media_folder = media == Media::photo ? photo_folder : video_folder;
        if (path.empty() && !title_id(name) && !media_folder) continue;
        if ((media == Media::photo ? video_folder : photo_folder) ||
                name == "thumbnails" || name == "thumbnail") continue;

        const int parent = dirfd(directory);
        const std::string full_path = folder + "/" + name;
        path.push_back(name);
        if (entry->d_type == DT_DIR || entry->d_type == DT_UNKNOWN) {
            const int child_fd = open_entry(parent, name, full_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
            auto child = as_directory(child_fd);
            if (!child && (errno == EACCES || errno == EPERM) && denied.empty()) {
                denied = std::string(child_fd < 0 ? "Abrir pasta " : "fdopendir ") + name + ": " + std::strerror(errno);
            }
            if (child && !scan(child.get(), full_path, path, media, files, denied)) return false;
        }
        if ((entry->d_type == DT_REG || entry->d_type == DT_UNKNOWN) && path.size() >= 2) {
            const auto end = path.end() - 1;
            auto game = std::find_if(path.begin(), end, title_id);
            if (game != end && *game == "NPXS20001") {
                const auto nested = std::find_if(game + 1, end, title_id);
                if (nested != end) game = nested;
            }
            if (has_media_extension(name, media) && game != path.end() - 1) {
                const int photo = open_entry(parent, name, full_path, O_RDONLY | O_NONBLOCK | O_NOFOLLOW);
                if (photo < 0 && (errno == EACCES || errno == EPERM) && denied.empty()) {
                    denied = "Arquivo " + name + ": " + std::strerror(errno);
                }
                if (photo >= 0) {
                    struct stat info {};
                    const bool regular = fstat(photo, &info) == 0 && S_ISREG(info.st_mode);
                    close(photo);
                    if (regular) files.push_back({media, *game, name, path});
                }
            }
        }
        path.pop_back();
    }
}

std::string json_string(const std::string& value)
{
    std::string result = "\"";
    for (unsigned char c : value) {
        if (c == '"' || c == '\\') {
            result += '\\';
            result += static_cast<char>(c);
        } else if (c < 32) {
            char escape[7];
            std::snprintf(escape, sizeof(escape), "\\u%04x", static_cast<unsigned>(c));
            result += escape;
        } else {
            result += static_cast<char>(c);
        }
    }
    return result + '"';
}

std::string encoded_name(const std::string& name)
{
    constexpr char hex[] = "0123456789ABCDEF";
    std::string value;
    for (unsigned char c : name) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
            value += static_cast<char>(c);
        } else {
            value += '%';
            value += hex[c >> 4];
            value += hex[c & 15];
        }
    }
    return value;
}

bool wait_for_write(int socket)
{
    pollfd writable {socket, POLLOUT, 0};
    int result;
    do {
        result = poll(&writable, 1, 15000);
    } while (result < 0 && errno == EINTR);
    if (result < 0) return false;
    if (result == 0) {
        errno = ETIMEDOUT;
        return false;
    }
    if ((writable.revents & POLLOUT) == 0 || (writable.revents & (POLLERR | POLLHUP | POLLNVAL))) {
        errno = EPIPE;
        return false;
    }
    return true;
}

std::size_t send_all(int socket, const char* data, std::size_t size)
{
#if defined(PS4) || defined(GALLERY_USE_PS4_SEND_FLAGS)
    // OpenOrbis exposes Linux's message flags but the PS4 socket ABI uses FreeBSD's.
    constexpr int no_sigpipe = 0x20000;
    constexpr int dont_wait = 0x80;
    constexpr int flags = no_sigpipe | dont_wait;
#elif defined(MSG_NOSIGNAL)
    constexpr int flags = MSG_NOSIGNAL | MSG_DONTWAIT;
#else
    constexpr int flags = MSG_DONTWAIT;
#endif
    std::size_t written = 0;
    unsigned retries = 0;
    while (written < size) {
        const auto sent = send(socket, data + written, size - written, flags);
        if (sent > 0) {
            written += static_cast<std::size_t>(sent);
            retries = 0;
            continue;
        }
        if (sent == 0) {
            errno = EPIPE;
            break;
        }
        if (errno == EINTR) continue;
        if ((errno != EAGAIN && errno != EWOULDBLOCK) || ++retries > 3 || !wait_for_write(socket)) break;
    }
    return written;
}

bool headers(int socket, const char* status, const char* mime, std::uint64_t size,
        const std::string& extra = {})
{
    const std::string response = std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + mime
        + "\r\nContent-Length: " + std::to_string(size)
        + "\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n"
          "Cache-Control: no-store\r\n" + extra + "\r\n";
    return send_all(socket, response.data(), response.size()) == response.size();
}

void send_text(int socket, const char* status, const char* mime, const char* data,
        std::size_t size, bool head, const std::string& extra = {})
{
    if (headers(socket, status, mime, size, extra) && !head) send_all(socket, data, size);
}

void send_error(int socket, const char* status, bool head)
{
    send_text(socket, status, "text/plain; charset=utf-8", status, std::strlen(status), head);
}

int open_media(int root, const std::string& root_path, const File& file)
{
    int parent = root;
    std::string full_path = root_path;
    for (std::size_t i = 0; parent >= 0 && i < file.path.size(); ++i) {
        const bool last = i + 1 == file.path.size();
        const int flags = O_RDONLY | O_NOFOLLOW | (last ? O_NONBLOCK : O_DIRECTORY);
        full_path += "/" + file.path[i];
        const int next = open_entry(parent, file.path[i], full_path, flags);
        if (i != 0) close(parent);
        parent = next;
    }
    return parent;
}

ssize_t read_file(int fd, char* data, std::size_t size)
{
    ssize_t received;
    do {
        received = read(fd, data, size);
    } while (received < 0 && errno == EINTR);
    return received;
}

const char* photo_type(const char* bytes, std::size_t size)
{
    constexpr unsigned char jpeg[] = {0xff, 0xd8, 0xff};
    constexpr unsigned char png[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    if (size >= sizeof(jpeg) && std::memcmp(bytes, jpeg, sizeof(jpeg)) == 0) return "image/jpeg";
    if (size >= sizeof(png) && std::memcmp(bytes, png, sizeof(png)) == 0) return "image/png";
    return nullptr;
}

std::string_view trim_header(std::string_view value)
{
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string_view::npos) return {};
    return value.substr(first, value.find_last_not_of(" \t") - first + 1);
}

bool header_matches(std::string_view value, std::string_view expected)
{
    return value.size() == expected.size() && std::equal(value.begin(), value.end(), expected.begin(),
        [](unsigned char actual, char lower) { return std::tolower(actual) == lower; });
}

std::string_view header_value(std::string_view headers, std::string_view name)
{
    while (!headers.empty()) {
        const auto end = headers.find("\r\n");
        if (end == std::string_view::npos || end == 0) break;
        const auto line = headers.substr(0, end);
        const auto colon = line.find(':');
        if (colon != std::string_view::npos && header_matches(line.substr(0, colon), name)) {
            return trim_header(line.substr(colon + 1));
        }
        headers.remove_prefix(end + 2);
    }
    return {};
}

bool parse_offset(std::string_view text, std::uint64_t& number)
{
    if (text.empty()) return false;
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    number = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        const auto digit = static_cast<unsigned>(c - '0');
        number = number > (maximum - digit) / 10 ? maximum : number * 10 + digit;
    }
    return true;
}

struct ByteRange {
    std::uint64_t start;
    std::uint64_t length;
    bool partial;
};

ByteRange byte_range(std::string_view header, std::uint64_t size)
{
    const ByteRange whole {0, size, false};
    if (!header_matches(header.substr(0, 6), "bytes=")) return whole;
    header.remove_prefix(6);
    const auto dash = header.find('-');
    if (dash == std::string_view::npos || header.find(',') != std::string_view::npos) return whole;

    const auto start_text = header.substr(0, dash);
    const auto end_text = header.substr(dash + 1);
    std::uint64_t first = 0;
    std::uint64_t last = size == 0 ? 0 : size - 1;
    if (start_text.empty()) {
        std::uint64_t suffix;
        if (!parse_offset(end_text, suffix)) return whole;
        const auto length = std::min(size, suffix);
        return {size - length, length, true};
    }
    if (!parse_offset(start_text, first)) return whole;
    if (!end_text.empty() && !parse_offset(end_text, last)) return whole;
    if (first >= size || first > last) return {0, 0, true};
    return {first, std::min(last, size - 1) - first + 1, true};
}

void send_media(int socket, const MediaSource& source, const File& file,
        bool download, bool head, std::string_view range_header, std::string& transfer_error)
{
    const int fd = open_media(dirfd(source.directory.get()), source.path, file);
    struct stat info {};
    if (fd < 0 || fstat(fd, &info) != 0 || !S_ISREG(info.st_mode)) {
        if (fd >= 0) close(fd);
        send_error(socket, "404 Not Found", head);
        return;
    }

    // The OpenOrbis stat layout can report a different size from the PS4 kernel.
    const off_t end = lseek(fd, 0, SEEK_END);
    if (end < 0 || lseek(fd, 0, SEEK_SET) != 0) {
        close(fd);
        send_error(socket, "500 Internal Server Error", head);
        return;
    }

    const auto file_size = static_cast<std::uint64_t>(end);
    const bool video = file.media == Media::video;
    const auto range = byte_range(video && !head ? range_header : std::string_view{}, file_size);
    std::string extra;
    if (video) extra = "Accept-Ranges: bytes\r\n";
    if (range.partial && range.length == 0) {
        close(fd);
        extra += "Content-Range: bytes */" + std::to_string(file_size) + "\r\n";
        headers(socket, "416 Range Not Satisfiable", "text/plain", 0, extra);
        return;
    }
    if (range.partial) {
        extra += "Content-Range: bytes " + std::to_string(range.start) + "-"
            + std::to_string(range.start + range.length - 1) + "/" + std::to_string(file_size) + "\r\n";
    }
    if (range.start != 0 && lseek(fd, static_cast<off_t>(range.start), SEEK_SET) != static_cast<off_t>(range.start)) {
        close(fd);
        send_error(socket, "500 Internal Server Error", head);
        return;
    }

    const auto size = range.length;
    std::array<char, 8192> buffer;
    const auto prefix_size = video ? 0 : std::min<std::uint64_t>(size, 8);
    std::size_t loaded = 0;
    while (loaded < prefix_size) {
        const auto received = read_file(fd, buffer.data() + loaded, prefix_size - loaded);
        if (received <= 0) {
            close(fd);
            send_error(socket, "500 Internal Server Error", head);
            return;
        }
        loaded += received;
    }

    const char* mime = video ? "video/mp4" : photo_type(buffer.data(), loaded);
    if (!mime && !download) {
        close(fd);
        constexpr char error[] = "O arquivo não tem uma assinatura JPEG ou PNG válida.";
        send_text(socket, "422 Unprocessable Content", "text/plain; charset=utf-8",
            error, sizeof(error) - 1, head);
        return;
    }

    if (download) {
        const char* extension = ".bin";
        if (video) extension = ".mp4";
        else if (mime) extension = std::strcmp(mime, "image/png") == 0 ? ".png" : ".jpg";
        extra += std::string("Content-Disposition: attachment; filename=\"captura") + extension
            + "\"; filename*=UTF-8''" + encoded_name(file.name) + "\r\n";
    }

    const auto record_error = [&](const char* operation, const char* reason, std::uint64_t sent) {
        transfer_error = file.name + ": " + operation + " (" + reason + "), "
            + std::to_string(sent) + "/" + std::to_string(size) + " bytes enviados";
    };
    const char* status = range.partial ? "206 Partial Content" : "200 OK";
    if (!headers(socket, status, mime ? mime : "application/octet-stream", size, extra)) {
        record_error("cabecalho HTTP", std::strerror(errno), 0);
    } else if (!head) {
        std::uint64_t sent = 0;
        std::size_t pending = loaded;
        while (sent < size) {
            if (pending == 0) {
                const auto received = read_file(fd, buffer.data(), std::min<std::uint64_t>(buffer.size(), size - sent));
                if (received <= 0) {
                    record_error("ler arquivo", received == 0 ? "fim prematuro" : std::strerror(errno), sent);
                    break;
                }
                pending = static_cast<std::size_t>(received);
            }
            const auto written = send_all(socket, buffer.data(), pending);
            sent += written;
            if (written != pending) {
                // A video player routinely cancels a range when the user seeks elsewhere.
                if (!video || download || (errno != EPIPE && errno != ECONNRESET)) {
                    record_error("enviar", std::strerror(errno), sent);
                }
                break;
            }
            pending = 0;
        }
    }
    close(fd);
}
}

namespace {
MediaSource choose_source(std::initializer_list<const char*> roots, Media media,
        std::vector<File>& catalog, std::string& error)
{
    MediaSource empty;
    for (const char* root : roots) {
        const int fd = open(root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
        if (fd < 0) {
            error = std::string("Abrir: ") + std::strerror(errno) + " em " + root;
            continue;
        }
        auto directory = as_directory(fd);
        if (!directory) {
            error = std::string("fdopendir: ") + std::strerror(errno) + " em " + root;
            continue;
        }

        std::vector<std::string> path;
        std::vector<File> files;
        std::string denied;
        if (!scan(directory.get(), root, path, media, files, denied)) {
            error = std::string("Listar: ") + std::strerror(errno) + " em " + root;
            continue;
        }
        if (!files.empty()) {
            for (auto& file : files) catalog.push_back(std::move(file));
            return {root, std::move(directory)};
        }
        if (!denied.empty()) {
            error = denied + " em " + root;
        } else if (!empty.directory) {
            empty = {root, std::move(directory)};
        }
    }
    return empty;
}
}

struct Gallery::Catalog {
    MediaSource photos;
    MediaSource videos;
    std::vector<File> files;
    std::string json;
};

Gallery::Gallery() : catalog_(new Catalog) {}

Gallery::~Gallery()
{
    if (listener_ >= 0) close(listener_);
    delete catalog_;
}

bool Gallery::load(std::initializer_list<const char*> photo_roots,
                   std::initializer_list<const char*> video_roots)
{
    catalog_error_.clear();
    video_error_.clear();
    auto& files = catalog_->files;
    files.clear();
    catalog_->photos = choose_source(photo_roots, Media::photo, files, catalog_error_);
    photo_count_ = files.size();
    catalog_->videos = choose_source(video_roots, Media::video, files, video_error_);
    video_count_ = files.size() - photo_count_;
    if (catalog_->videos.directory) video_error_.clear();

    if (!catalog_->photos.directory && !catalog_->videos.directory) {
        if (catalog_error_.empty()) catalog_error_ = video_error_;
        return false;
    }

    std::sort(files.begin(), files.end(), [](const File& left, const File& right) {
        if (left.group != right.group) return left.group < right.group;
        if (left.media != right.media) return left.media == Media::photo;
        return left.path > right.path;
    });

    std::string& json = catalog_->json;
    json = "[";
    for (std::size_t begin = 0; begin < files.size();) {
        const auto& group = files[begin].group;
        if (begin != 0) json += ',';
        json += "{\"id\":" + json_string(group);
        for (const auto media : {Media::photo, Media::video}) {
            json += media == Media::photo ? ",\"photos\":[" : ",\"videos\":[";
            bool first = true;
            while (begin < files.size() && files[begin].group == group && files[begin].media == media) {
                if (!first) json += ',';
                first = false;
                json += "{\"id\":" + std::to_string(begin) + ",\"name\":" + json_string(files[begin].name) + '}';
                ++begin;
            }
            json += ']';
        }
        json += '}';
    }
    json += ']';
    return true;
}

bool Gallery::start(const char* address, std::uint16_t port)
{
    sockaddr_in target {};
#if defined(__FreeBSD__) || defined(PS4)
    target.sin_len = sizeof(target);
#endif
    target.sin_family = AF_INET;
    target.sin_port = htons(port);
    if (inet_pton(AF_INET, address, &target.sin_addr) != 1) {
        error_ = "Endereco IPv4 invalido";
        return false;
    }
    listener_ = socket(AF_INET, SOCK_STREAM, 0);
    if (listener_ < 0) {
        error_ = std::string("socket: ") + std::strerror(errno);
        return false;
    }
    const int yes = 1;
    setsockopt(listener_, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    if (bind(listener_, reinterpret_cast<sockaddr*>(&target), sizeof(target)) != 0 || listen(listener_, 16) != 0) {
        error_ = std::string("HTTP: ") + std::strerror(errno);
        return false;
    }
    return true;
}

int Gallery::accept_ready() const
{
    if (listener_ < 0 || listener_ >= FD_SETSIZE) return -1;
    fd_set ready;
    FD_ZERO(&ready);
    FD_SET(listener_, &ready);
    timeval poll_timeout {0, 200000};
    if (select(listener_ + 1, &ready, nullptr, nullptr, &poll_timeout) <= 0) return -1;
    return accept(listener_, nullptr, nullptr);
}

void Gallery::serve_once()
{
    int client;
    {
        const std::lock_guard<std::mutex> lock(accept_mutex_);
        client = accept_ready();
    }
    if (client < 0) return;

    const timeval io_timeout {3, 0};
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &io_timeout, sizeof(io_timeout));
#ifdef SO_NOSIGPIPE
    const int yes = 1;
    setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes));
#endif
    respond(client);
    close(client);
}

void Gallery::respond(int client)
{
    std::array<char, 8192> buffer;
    std::string request;
    while (request.find("\r\n\r\n") == std::string::npos) {
        if (request.size() == buffer.size()) {
            send_error(client, "431 Request Header Fields Too Large", false);
            return;
        }
        const auto size = recv(client, buffer.data(), buffer.size() - request.size(), 0);
        if (size < 0 && errno == EINTR) continue;
        if (size <= 0) return;
        request.append(buffer.data(), size);
    }
    const auto end = request.find("\r\n");
    const auto first = request.find(' ');
    const auto second = first < end ? request.find(' ', first + 1) : std::string::npos;
    if (second >= end) {
        send_error(client, "400 Bad Request", false);
        return;
    }
    const auto method = request.substr(0, first);
    const bool head = method == "HEAD";
    if (method != "GET" && !head) {
        headers(client, "405 Method Not Allowed", "text/plain", 0, "Allow: GET, HEAD\r\n");
        return;
    }
    const auto target = request.substr(first + 1, second - first - 1);
    if (target == "/api/transfer-error") {
        std::string latest;
        {
            const std::lock_guard<std::mutex> lock(transfer_mutex_);
            latest = last_transfer_error_;
        }
        if (latest.empty()) {
            constexpr char status[] = "Nenhuma interrupção de transferência registrada.";
            send_text(client, "200 OK", "text/plain; charset=utf-8", status, sizeof(status) - 1, head);
        } else {
            send_text(client, "200 OK", "text/plain; charset=utf-8",
                latest.data(), latest.size(), head);
        }
        return;
    }
    if (target == "/api/gallery") {
        if (!catalog_->photos.directory && !catalog_->videos.directory) {
            send_text(client, "503 Service Unavailable", "text/plain; charset=utf-8",
                catalog_error_.data(), catalog_error_.size(), head);
            return;
        }
        const auto& json = catalog_->json;
        send_text(client, "200 OK", "application/json; charset=utf-8", json.data(), json.size(), head,
            catalog_->videos.directory ? "" : "X-Video-Source: unavailable\r\n");
        return;
    }
    for (const auto& asset : web_assets) {
        if (target == asset.path) {
            send_text(client, "200 OK", asset.mime, asset.data, asset.size, head);
            return;
        }
    }

    const bool download = target.compare(0, 10, "/download/") == 0;
    const bool video = target.compare(0, 7, "/video/") == 0;
    const bool photo = target.compare(0, 7, "/photo/") == 0;
    if (download || video || photo) {
        const std::string id = target.substr(download ? 10 : 7);
        if (!id.empty() && id.size() <= 9 &&
                id.find_first_not_of("0123456789") == std::string::npos) {
            const auto index = std::stoul(id);
            if (index < catalog_->files.size()) {
                const auto& file = catalog_->files[index];
                const bool is_video = file.media == Media::video;
                if (download || video == is_video) {
                    const auto& source = is_video ? catalog_->videos : catalog_->photos;
                    const std::string_view request_headers(request.data() + end + 2, request.size() - end - 2);
                    std::string_view range;
                    if (header_value(request_headers, "if-range").empty()) range = header_value(request_headers, "range");
                    std::string error;
                    send_media(client, source, file, download, head, range, error);
                    if (!error.empty()) {
                        const std::lock_guard<std::mutex> lock(transfer_mutex_);
                        last_transfer_error_ = std::move(error);
                    }
                    return;
                }
            }
        }
    }
    send_error(client, "404 Not Found", head);
}
