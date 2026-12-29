#pragma once
#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace buzz_phone::network {
struct Address {
    std::string ip, name;
    unsigned priority;
    uint64_t metric;
};

inline bool starts(std::string_view s, std::initializer_list<std::string_view> prefixes) {
    for(auto prefix:prefixes)if(s.substr(0,prefix.size())==prefix)return true;
    return false;
}

// An adapter can be virtual and still provide the real LAN (external Hyper-V
// switch, a Linux bridge or a hotspot). Don't blacklist whole IP subnets.
inline void consider(std::vector<Address>& out, std::string ip, std::string name,
                     std::string description, bool lan, bool gateway, uint64_t metric) {
    auto lower=[](std::string value) {
        for(auto& c:value)if(c>='A'&&c<='Z')c+=('a'-'A');
        return value;
    };
    const auto id=lower(name);
    const auto info=id+" "+lower(description);
    auto contains=[&](const char* part){return info.find(part)!=std::string::npos;};
    const bool container=starts(id,{"docker","veth","cni","flannel","podman","lxcbr","virbr","vboxnet","vmnet","br-","awdl","llw","p2p-"}) &&
                         !starts(id,{"vethernet"});
    if(!gateway && (container || contains("docker") || contains("host-only") ||
       contains("virtualbox") || contains("vmware") || contains("default switch") ||
       starts(id,{"vethernet (wsl","vethernet (nat","vethernet (internal"})))return;
    const bool tunnel=starts(id,{"tun","utun","tap","wg","tailscale","zt","ppp","ipsec","nordlynx","rmnet"}) ||
                      contains("vpn") || contains("wireguard") || contains("tailscale") ||
                      contains("zerotier") || contains("wintun") || contains("tap-windows");
    const bool internal=!gateway && (contains("hyper-v") || starts(id,{"vethernet"}));
    const bool local=lan || starts(id,{"en","eth","wl","wifi","ap0","swlan","bridge100"});
    const unsigned rank=starts(ip,{"169.254."})?5:tunnel||internal?4:
                        gateway&&local?0:gateway?1:local?2:3;
    out.push_back({std::move(ip),std::move(name),rank,metric});
}

inline void order(std::vector<Address>& entries) {
    std::sort(entries.begin(),entries.end(),[](const Address& a,const Address& b){
        return std::tie(a.priority,a.metric,a.name,a.ip)<std::tie(b.priority,b.metric,b.name,b.ip);
    });
    std::set<std::string> seen;
    entries.erase(std::remove_if(entries.begin(),entries.end(),[&](const auto& a){
        return !seen.insert(a.ip).second;
    }),entries.end());
    // Local diagnostics only. Never encode a loopback address in a phone QR.
    if(entries.empty())entries.push_back({"127.0.0.1","",6,0});
}
}
