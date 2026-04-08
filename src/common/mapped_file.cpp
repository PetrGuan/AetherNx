#include "common/mapped_file.h"
#include "common/log.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace aethernx {

MappedFile::~MappedFile() { close(); }

MappedFile::MappedFile(MappedFile&& other) noexcept
    : data_(other.data_), size_(other.size_) {
#ifdef _WIN32
    file_handle_ = other.file_handle_;
    mapping_handle_ = other.mapping_handle_;
    other.file_handle_ = nullptr;
    other.mapping_handle_ = nullptr;
#else
    fd_ = other.fd_;
    other.fd_ = -1;
#endif
    other.data_ = nullptr;
    other.size_ = 0;
}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
    if (this != &other) {
        close();
        data_ = other.data_;
        size_ = other.size_;
#ifdef _WIN32
        file_handle_ = other.file_handle_;
        mapping_handle_ = other.mapping_handle_;
        other.file_handle_ = nullptr;
        other.mapping_handle_ = nullptr;
#else
        fd_ = other.fd_;
        other.fd_ = -1;
#endif
        other.data_ = nullptr;
        other.size_ = 0;
    }
    return *this;
}

bool MappedFile::open(const std::filesystem::path& path) {
    close();

#ifdef _WIN32
    file_handle_ = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file_handle_ == INVALID_HANDLE_VALUE) {
        LOG_ERROR(Loader, "MappedFile: Failed to open {}", path.string());
        file_handle_ = nullptr;
        return false;
    }

    LARGE_INTEGER file_size;
    GetFileSizeEx(file_handle_, &file_size);
    size_ = static_cast<size_t>(file_size.QuadPart);

    mapping_handle_ = CreateFileMappingW(file_handle_, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping_handle_) {
        LOG_ERROR(Loader, "MappedFile: CreateFileMapping failed for {}", path.string());
        CloseHandle(file_handle_);
        file_handle_ = nullptr;
        return false;
    }

    data_ = static_cast<u8*>(MapViewOfFile(mapping_handle_, FILE_MAP_READ, 0, 0, 0));
    if (!data_) {
        LOG_ERROR(Loader, "MappedFile: MapViewOfFile failed for {}", path.string());
        CloseHandle(mapping_handle_);
        CloseHandle(file_handle_);
        mapping_handle_ = nullptr;
        file_handle_ = nullptr;
        return false;
    }
#else
    fd_ = ::open(path.c_str(), O_RDONLY);
    if (fd_ < 0) {
        LOG_ERROR(Loader, "MappedFile: Failed to open {}", path.string());
        return false;
    }

    struct stat st;
    if (fstat(fd_, &st) != 0) {
        LOG_ERROR(Loader, "MappedFile: fstat failed for {}", path.string());
        ::close(fd_);
        fd_ = -1;
        return false;
    }
    size_ = static_cast<size_t>(st.st_size);

    data_ = static_cast<u8*>(mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd_, 0));
    if (data_ == MAP_FAILED) {
        LOG_ERROR(Loader, "MappedFile: mmap failed for {}", path.string());
        data_ = nullptr;
        ::close(fd_);
        fd_ = -1;
        return false;
    }
#endif

    LOG_INFO(Loader, "MappedFile: Mapped {} ({} bytes)", path.string(), size_);
    return true;
}

void MappedFile::close() {
#ifdef _WIN32
    if (data_) { UnmapViewOfFile(data_); data_ = nullptr; }
    if (mapping_handle_) { CloseHandle(mapping_handle_); mapping_handle_ = nullptr; }
    if (file_handle_) { CloseHandle(file_handle_); file_handle_ = nullptr; }
#else
    if (data_) { munmap(data_, size_); data_ = nullptr; }
    if (fd_ >= 0) { ::close(fd_); fd_ = -1; }
#endif
    size_ = 0;
}

} // namespace aethernx
