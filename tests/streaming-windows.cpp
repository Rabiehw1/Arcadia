// SPDX-License-Identifier: GPL-2.0-or-later
// Opt-in local service test. No real device is removed and the service ends offline.
#include "../src/streaming-windows.h"
#include "../src/streaming-brand.h"
#include <windows.h>
#include <objbase.h>
#include <iostream>
#include <stdexcept>
using namespace streaming;

static void require(bool ok,const char* what)
{
    if(!ok)throw std::runtime_error(what);
}
int main(int argc,char** argv)
{
    if(argc==3 && std::string_view(argv[1])=="--update-state"){
        try{
            std::cout<<(serviceUpdateAvailable(argv[2])?"update available":"up to date")<<'\n';
            return 0;
        }catch(const std::exception& e){
            std::cerr<<e.what()<<'\n';
            return 1;
        }
    }
    if(argc==2 && std::string_view(argv[1])=="--status"){
        try{
            auto status=hostRequest({{"action","status"}});
            std::cout<<Json{{"version",status.at("version")},{"active",status.at("active")},
                {"paired",status.value("clients",Json::array()).size()}}.dump()<<'\n';
            return 0;
        }catch(const std::exception& e){
            std::cerr<<e.what()<<'\n';
            return 1;
        }
    }
    if(argc!=2 || std::string(argv[1])!="--isolated-loopback")return 2;
    bool started=false;
    auto com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    int result=0;
    try{
        require(serviceInstalled(),"Host service is missing");
        require(!hostRequest({{"action","status"}}).at("active").get<bool>(),"Service is already hosting");
        auto image=cover(paths::exeDir()/"assets"/"helios.png");
        require(!image.empty() && image.size()<75000,"Artwork conversion failed");
        auto id=gameId("test","test-title");
        Json registration={{"action","start"},{"address","127.0.0.1"},{"bitrate",25000},
            {"desktop",false},{"tiles","favourites"},{"games",Json::array({{{"id",id},{"name","Test title"},{"cover",image}}})}};
        auto r=hostRequest(registration);
        started=true;
        require(r.at("active") && r.at("tiles")=="favourites" && r.at("bitrate")==25000,"Tile registration");
        auto second=hostRequest({{"action","status"}});
        require(second.at("active") && second.at("address")=="127.0.0.1","Host did not survive reconnection");
        std::cout<<"Windows pipe ownership, tile registration, PNG cover, bitrate, service state and local binding OK\n";
    }catch(const std::exception& e){
        std::cerr<<e.what()<<'\n';
        result=1;
    }
    if(started){
        try{require(!hostRequest({{"action","stop"}}).at("active").get<bool>(),"Host did not stop");}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';result=1;}
    }
    if(SUCCEEDED(com))CoUninitialize();
    return result;
}
