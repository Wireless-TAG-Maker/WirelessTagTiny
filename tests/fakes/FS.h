#pragma once
#include <memory>
namespace fs {
struct FSImpl {
    const char *path = nullptr;
    void mountpoint(const char *p) { path = p; }
};
struct FS {
    explicit FS(std::shared_ptr<FSImpl> impl = {}) : _impl(impl) {}
    std::shared_ptr<FSImpl> _impl;
};
}
