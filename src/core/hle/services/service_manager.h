#pragma once
#include <memory>
#include <string>
#include <unordered_map>
namespace aethernx {
class HleService {
public:
    virtual ~HleService() = default;
    virtual std::string getName() const = 0;
};
class ServiceManager {
public:
    void registerService(std::unique_ptr<HleService> service) {
        auto name = service->getName();
        services_[name] = std::move(service);
    }
    HleService* getService(const std::string& name) {
        auto it = services_.find(name);
        return it != services_.end() ? it->second.get() : nullptr;
    }
private:
    std::unordered_map<std::string, std::unique_ptr<HleService>> services_;
};
} // namespace aethernx
