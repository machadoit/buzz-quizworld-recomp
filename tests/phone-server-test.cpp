#include "../port/phone_server.h"
#include "../port/phone_network.h"
#include "../third_party/cpp-httplib/httplib.h"
#include <atomic>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace buzz_phone;
#define check(b) do {if(!(b))throw std::runtime_error("Phone HTTP regression at line "+std::to_string(__LINE__));} while(false)
std::string field(const std::string& json,const std::string& name) {
    auto start=json.find('"'+name+"\":\"");check(start!=std::string::npos);start+=name.size()+4;
    return json.substr(start,json.find('"',start)-start);
}
void check_interfaces(){
    using namespace buzz_phone::network;
    std::vector<Address> list;
    for(const char* name:{"docker0","br-abbcdef01234","veth56","vEthernet (WSL)","vboxnet0","vmnet1"})
        consider(list,"172.17.0.1",name,"",true,false,1);
    consider(list,"192.168.56.1","Ethernet 5","VirtualBox Host-Only Ethernet Adapter",true,false,1);
    check(list.empty());
    order(list);
    check(list.size()==1 && list.front().ip=="127.0.0.1");
    list.clear();
    consider(list,"10.0.0.1","WireGuard","",false,true,1);
    consider(list,"169.254.2.1","en2","",true,false,3);
    consider(list,"192.168.5.10","wlan0","",false,true,40);
    consider(list,"172.17.1.12","Ethernet","",true,true,10);
    consider(list,"172.17.1.12","tun0","",false,true,1);
    order(list);
    check(list.size()==4 && list.front().name=="Ethernet" && list[1].name=="wlan0");
    list.clear();
    consider(list,"10.0.0.2","utun2","",false,true,1);
    consider(list,"192.168.43.1","ap0","",false,false,0);
    order(list);
    check(list.front().name=="ap0");
    consider(list,"192.168.0.9","vEthernet (External)","Hyper-V Virtual Ethernet Adapter",true,true,3);
    order(list);
    check(list.front().name=="vEthernet (External)");
}
int main(int argc,char** argv){try {
    check_interfaces();
    if(argc==2&&std::string(argv[1])=="--serve") {
        Server demo;std::string message;
        check(demo.start(18730,8,[](unsigned p,uint8_t held,uint8_t pressed,bool release){if(pressed||release)std::cout<<"INPUT P"<<p+1<<" held="<<unsigned(held)<<" pressed="<<unsigned(pressed)<<" release="<<release<<std::endl;},message));
        for(const auto& url:demo.status().urls)std::cout<<url<<std::endl;
        std::cout<<"Press Enter to stop this test host."<<std::endl;
        std::string line;std::getline(std::cin,line);return 0;
    }
    std::atomic<unsigned> held{0},edges{0},releases{0};Server server;std::string error;unsigned port=0;
    // Rapidly toggling the setting must also stop a newly created listener
    // that has not accepted a single connection.
    for(unsigned i=0;i<8;++i) {
        unsigned candidate=18730;
        while(candidate<18750 && !server.start(candidate,4,[](unsigned,uint8_t,uint8_t,bool){},error))++candidate;
        check(candidate<18750);
        server.stop();
        check(!server.status().running);
    }
    for(unsigned i=18730;i<18750;++i)if(server.start(i,8,[&](unsigned p,uint8_t h,uint8_t b,bool r){if(p==7){held=h;if(b)++edges;if(r)++releases;}},error)){port=i;break;}
    check(port!=0);const auto status=server.status();check(status.running&&!status.urls.empty());
    Server competing;std::string conflict;
    check(!competing.start(port,4,[](unsigned,uint8_t,uint8_t,bool){},conflict)&&!conflict.empty());
    // Plain bookmarkable address: no pairing key in the URL.
    check(status.urls.size()==status.interface_names.size());
    check(status.urls[0].find('#')==std::string::npos&&status.urls[0].back()=='/');
    httplib::Client client("127.0.0.1",int(port));client.set_connection_timeout(2);client.set_read_timeout(3);
    auto page=client.Get("/");check(page&&page->status==200&&page->body.find("Your phone. Your buzzer.")!=std::string::npos);
    check(page->get_header_value("Content-Security-Policy").find("frame-ancestors 'none'")!=std::string::npos);
    for(const char* path:{"/controller.js","/style.css"}){auto r=client.Get(path);check(r&&r->status==200&&!r->body.empty());}
    auto forbidden=client.Get("/api/input");check(forbidden&&forbidden->status==403);
    auto no_header=client.Post("/api/join","room=x","application/x-www-form-urlencoded");check(no_header&&no_header->status==403);
    const httplib::Headers headers{{"X-Buzz-Controller","1"}};
    auto post=[&](const char* path,const std::string& data){auto r=client.Post(path,headers,data,"application/x-www-form-urlencoded");check(bool(r));return r;};
    check(post("/api/lobby","")->status==200);
    check(post("/api/lobby","room=anything")->status==200); // keys from old QR codes are ignored
    // The host committed the reservation but the browser lost the response.
    const std::string attempt="0123456789abcdef0123456789abcdef";
    const auto request="player=auto&name=Ada&attempt="+attempt;
    auto lost=post("/api/join",request);check(lost->status==200);
    server.set_locked(true);
    auto retry=post("/api/join",request);
    check(retry->status==200&&retry->body==lost->body);
    server.set_locked(false);
    check(!server.status().seats[1].reserved);
    auto other=post("/api/join","player=auto&name=Ada&attempt="+std::string(32,'b'));
    check(other->status==200&&server.status().seats[1].reserved);
    check(post("/api/leave","attempt="+attempt)->status==200);
    check(!server.status().seats[0].reserved&&server.status().seats[1].reserved);
    check(post("/api/leave","control="+field(other->body,"control"))->status==200);
    auto joined=post("/api/join","player=7&name=Ada");check(joined->status==200);
    const auto control=field(joined->body,"control"),resume=field(joined->body,"resume");
    check(control.size()==32&&resume.size()==32&&control!=resume);
    check(server.status().seats[7].reserved&&server.status().seats[7].online);
    check(post("/api/join","player=7&name=Bob")->status==409);
    const auto input="control="+control+"&seq=1&held=31&pressed=31";
    check(post("/api/input",input)->status==200&&held==31&&edges==1);
    check(post("/api/input",input)->status==200&&edges==1);
    check(post("/api/input","control="+control+"&seq=2&held=0&pressed=1")->status==200&&held==0&&edges==2);
    check(post("/api/input",input)->status==409&&held==0&&edges==2);
    httplib::Headers foreign=headers;foreign.emplace("Origin","https://example.com");
    auto rejected=client.Post("/api/input",foreign,input,"application/x-www-form-urlencoded");
    if(!rejected)std::cerr<<"Origin request transport error: "<<httplib::to_string(rejected.error())<<'\n';
    else if(rejected->status!=403)std::cerr<<"Origin response: "<<rejected->status<<' '<<rejected->body<<'\n';
    check(rejected&&rejected->status==403);
    check(post("/api/input",std::string(4096,'x'))->status==413);
    menu_available=true;
    const auto pause="control="+control+"&seq=3&held=0&pressed=0&menu=open";
    check(post("/api/input",pause)->status==200&&server.take_menu_command()==MenuCommand::open);
    check(post("/api/input",pause)->status==200&&server.take_menu_command()==MenuCommand::none);
    check(post("/api/input","control=invalid&seq=4&held=0&pressed=0&menu=resume")->status==401&&server.take_menu_command()==MenuCommand::none);
    menu_open=true;
    auto unpause=post("/api/input","control="+control+"&seq=4&held=0&pressed=0&menu=resume");
    check(unpause->status==200&&server.take_menu_command()==MenuCommand::resume);
    check(unpause->body.find("\"menu\":true")!=std::string::npos);
    auto second=post("/api/join","player=auto&name=Guest");
    check(second->status==200);
    auto guest=field(second->body,"control");
    auto nav=[&](const std::string& token,int seq,const std::string& command){
        check(post("/api/input","control="+token+"&seq="+std::to_string(seq)+"&held=0&pressed=0&menu="+command)->status==200);
    };
    nav(control,5,"down");nav(control,6,"accept");nav(guest,1,"unknown");
    check(server.take_menu_command()==MenuCommand::none);
    nav(guest,2,"right");nav(guest,2,"right");nav(guest,3,"accept");
    check(server.take_menu_command()==MenuCommand::right);
    check(server.take_menu_command()==MenuCommand::accept);
    check(server.take_menu_command()==MenuCommand::none);
    nav(guest,4,"back");menu_open=false;nav(guest,5,"down");
    check(server.take_menu_command()==MenuCommand::none);
    check(post("/api/leave","control="+guest)->status==200);
    server.set_locked(true);check(post("/api/join","player=0&name=Bob")->status==423);
    auto recovered=post("/api/join","resume="+resume+"&player=0");check(recovered->status==200);
    const auto current=field(recovered->body,"control");check(current!=control&&held==0);
    check(post("/api/input",input)->status==401);
    check(post("/api/input","control="+current+"&seq=1&held=1&pressed=1")->status==200&&held==1);
    std::this_thread::sleep_for(std::chrono::milliseconds(1450));check(held==0&&!server.status().seats[7].online&&server.status().seats[7].reserved);
    check(post("/api/input","control="+current+"&seq=2&held=0&pressed=0")->status==200);
    server.kick(7);check(!server.status().seats[7].reserved);
    check(post("/api/input","control="+current+"&seq=3&held=1&pressed=1")->status==401);
    server.reset();check(server.status().urls[0]==status.urls[0]&&!server.status().locked);
    check(post("/api/lobby","")->status==200); // the same address keeps working
    std::atomic<unsigned> completed{0},failed{0};std::vector<std::thread> phones;
    for(unsigned player=0;player<8;++player)phones.emplace_back([&,player] {
        httplib::Client phone("127.0.0.1",int(port));phone.set_read_timeout(3);
        auto joined=phone.Post("/api/join",headers,"player="+std::to_string(player)+"&name=Phone"+std::to_string(player+1),"application/x-www-form-urlencoded");
        if(!joined||joined->status!=200){++failed;return;}
        const auto control=field(joined->body,"control");
        for(unsigned sequence=1;sequence<=3;++sequence) {
            auto input=phone.Post("/api/input",headers,"control="+control+"&seq="+std::to_string(sequence)+"&held=0&pressed="+std::to_string(sequence==1?1u<<(player%5):0),"application/x-www-form-urlencoded");
            if(!input||input->status!=200){++failed;return;}
        }
        ++completed;
    });
    for(auto& phone:phones)phone.join();check(completed==8&&failed==0);
    for(const auto& seat:server.status().seats)check(seat.reserved&&seat.online);
    client.stop();server.stop();check(!server.status().running&&releases>0);
    // No HTTP request or sleep before stop: exercising only a server that
    // already handled a request misses the startup/shutdown race.
    for(int i=0;i<24;++i) {
        check(server.start(port,4,[](unsigned,uint8_t,uint8_t,bool){},error));
        check(server.status().running);
        server.stop();
        check(!server.status().running);
    }
    check(server.start(port,4,[](unsigned,uint8_t,uint8_t,bool){},error));
    auto restarted=client.Get("/");check(restarted&&restarted->status==200);
    server.stop();
    check(!server.start(80,4,[](unsigned,uint8_t,uint8_t,bool){},error)&&!error.empty());
    std::cout<<"PASS embedded HTTP: assets, open joining without a key, input, auth/origin/size limits, sequence protection, resume, expiry, host kick/reset/stop\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
