#pragma once

#include <cstdint>
#include <initializer_list>
#include <mutex>
#include <string>

class Gallery {
public:
    Gallery();
    ~Gallery();
    Gallery(const Gallery&) = delete;
    Gallery& operator=(const Gallery&) = delete;

    bool load(std::initializer_list<const char*> photo_roots,
              std::initializer_list<const char*> video_roots);
    bool start(const char* address, std::uint16_t port);
    void serve_once();
    const std::string& catalog_error() const { return catalog_error_; }
    const std::string& video_error() const { return video_error_; }
    const std::string& error() const { return error_; }
    std::size_t photo_count() const { return photo_count_; }
    std::size_t video_count() const { return video_count_; }

private:
    int accept_ready() const;
    void respond(int client);

    std::mutex accept_mutex_;
    std::mutex transfer_mutex_;
    std::string catalog_error_;
    std::string video_error_;
    std::string last_transfer_error_;
    std::string error_;
    int listener_ = -1;
    std::size_t photo_count_ = 0;
    std::size_t video_count_ = 0;

    struct Catalog;
    Catalog* catalog_ = nullptr;
};
