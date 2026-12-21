// SPDX-License-Identifier: GPL-2.0-or-later
#include "streaming.h"
#include "streaming-brand.h"
#include "desk.h"
#include "artwork.h"
#include <SDL.h>
#ifdef _WIN32
#include "streaming-windows.h"
#include "streaming-session.h"
#include <windows.h>
#include <objbase.h>
#include <array>
#include <future>
#include <chrono>
#include <algorithm>
#include <cstring>

namespace streaming {
using namespace desk;
static const char* policies[]={"none","favourites","recent"};
static const int rates[]={15000,25000,50000};
static constexpr auto off="127.0.0.1";

struct Model {
    Json status=Json::object();
    std::future<Json> task;
    Addresses addresses{{off,"This PC only"}};
    std::string action, message, request, launchId, forget;
    std::array<char,5> pin{};
    bool initialized=false, installed=false, driver=false, active=false, attached=false;
    TvWindow tv;
    DisconnectPause pause;
    unsigned long publishedPid=0;
    unsigned rate=0;
    bool tvPoll=false;
    Uint64 retryPauseAt=0;
    bool focus=false, opening=false, inTV=false, sawStream=false, ready=false;
    Uint64 pollAt=0, checkAt=0, lastView=0, tvStarted=0;
    int adapter=0, quality=1, policy=0;
    bool pending() const {return task.valid();}
    bool busy() const {return pending() && action!="status";}
};
static Model m;
static Artwork emblem;

static void load()
{
    if(m.initialized)return;
    m.initialized=true;
    std::string text;
    if(paths::readFile(hostProfile()/"helios.conf",text)){
        if(text.find("max_bitrate = 50000")!=std::string::npos)m.quality=2;
        if(text.find("max_bitrate = 15000")!=std::string::npos)m.quality=0;
    }
    if(paths::readFile(paths::dataRoot()/"streaming.json",text)){
        auto cfg=Json::parse(text,nullptr,false);
        if(cfg.is_object()){
            for(int i=0;i<3;i++){
                if(cfg["quality"]==rates[i])m.quality=i;
                if(cfg["tiles"]==policies[i])m.policy=i;
            }
        }
    }
    m.addresses=adapters();
    m.installed=serviceInstalled();
    m.driver=driverInstalled();
}
static void save()
{
    paths::writeFileAtomic(paths::dataRoot()/"streaming.json",
        Json{{"quality",rates[m.quality]},{"tiles",policies[m.policy]}}.dump());
}

static std::vector<Tile> libraryTiles(App& app)
{
    std::vector<Tile> list;
    if(!m.policy)return list;
    for(auto& v:app.consoles()){
        if(!v.installed.current)continue;
        for(const auto& g:v.games){
            auto key=paths::toUtf8(g.path);
            bool bookmark=app.library().bookmarked(key);
            auto played=app.library().lastPlayed(key);
            if(m.policy==1?!bookmark:played<=0)continue;
            auto art=app.library().cover(key);
            if(art.empty())art=g.boxart;
            list.push_back({gameId(v.console.id,key),g.info.title.empty()?g.title:g.info.title,art,played,bookmark});
        }
    }
    return selectTiles(std::move(list),policies[m.policy]);
}

// Pipe transfers, setup, and artwork conversion run outside the UI thread.
// A status poll may finish while a user acts. Queue that operation exactly once.
static Json queued;
static std::vector<Tile> queuedTiles;
static void submit(Json command,std::vector<Tile> games={})
{
    if(m.pending()){
        if(!m.busy() && queued.is_null()){
            queued=std::move(command);
            queuedTiles=std::move(games);
        }
        return;
    }
    m.action=command.at("action").get<std::string>();
    m.tvPoll=m.inTV;
    if(m.action!="status")m.message.clear();
    m.task=std::async(std::launch::async,[command=std::move(command),games=std::move(games)]() mutable {
        struct Com {
            HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            ~Com(){if(SUCCEEDED(result))CoUninitialize();}
        } com;
        auto action=command.at("action").get<std::string>();
        if(action=="install" || action=="driver"){
            return Json{{"changed",install(action=="driver")}};
        }
        if(action=="start"){
            command["games"]=Json::array();
            for(const auto& game:games)
                command["games"].push_back({{"id",game.id},{"name",game.name},{"cover",cover(paths::fromUtf8(game.artwork))}});
        }
        auto response=hostRequest(command);
        if(!response.contains("active"))return hostRequest({{"action","status"}});
        return response;
    });
}
static unsigned long gamePid(const App& app)
{
    return app.emulatorRunning() && !app.editingEmulator() ? app.emulatorPid() : 0;
}
static void finish(const App& app)
{
    if(!m.pending()||m.task.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
    try{
        auto result=m.task.get();
        if(m.action=="install"||m.action=="driver"){
            m.installed=serviceInstalled();
            m.driver=driverInstalled();
            m.message=result.value("changed",false)?"Setup finished.":
                m.action=="install"?"Helios is up to date.":"Controller driver is already installed.";
        }else{
            m.attached=m.ready=true;
            bool wasActive=m.active;
            m.active=result.value("active",false);
            if(m.active && !wasActive) {
                auto ip=result.value("address","");
                for(int i=0;i<(int)m.addresses.size();i++)if(m.addresses[i].first==ip)m.adapter=i;
                for(int i=0;i<3;i++){
                    if(result["bitrate"]==rates[i])m.quality=i;
                    if(result["tiles"]==policies[i])m.policy=i;
                }
            }
            // Ignore polls started before this launch, failed broker requests and
            // responses without a connection state. None is evidence of a lost TV.
            if(m.inTV && m.tvPoll && result.contains("streaming") && result["streaming"].is_boolean()){
                const bool connected=result.at("streaming").get<bool>();
                if(connected)m.sawStream=true;
                m.pause.observe(connected,gamePid(app),app.introPending());
                m.retryPauseAt=0;
            }
            auto& pending=result["pending"];
            auto next=pending.empty()?std::string():pending.front().value("id","");
            if(m.request!=next){m.pin.fill(0);m.request=next;}
            m.status=std::move(result);
            if(!m.status.value("error","").empty())m.message=m.status.value("error","");
            else if(m.action=="forget")m.message="Device removed.";
            else if(m.action=="start")m.message="Add this PC in Moonlight using the address above.";
            else if(m.action=="stop")m.message="Streaming is off.";
            else if(m.action=="pair")m.message="PIN sent. Check Moonlight on the TV.";
        }
    }catch(const std::exception& e){
        if(m.action=="status"){m.attached=false;m.installed=serviceInstalled();}
        m.message=e.what();
    }
    m.pollAt=SDL_GetTicks64()+(m.action=="status"?950:250);
    if(!queued.is_null()){
        Json request=std::move(queued);queued=nullptr;
        submit(std::move(request),std::move(queuedTiles));
    }
}

static bool requestLibrary(App& app,SDL_Window* window)
{
    static const auto home=hostProfile();
    if(home.empty())return false;
#ifdef ARCADIA_ISOLATED_PREVIEW
    constexpr bool preview=true;
#else
    constexpr bool preview=false;
#endif
    auto request=takeRequest(home/(GetEnvironmentVariableW(L"ARCADIA_PRIVATE_TV",nullptr,0) ? "tv-private-request.json" : requestName(preview)));
    if(!request || app.emulatorRunning() || app.introPending())return false;
    load();
    if(!m.tv.enter(window,*request))return false;
    m.focus=m.inTV=true;
    m.sawStream=m.tvPoll=false;
    m.pause={};
    m.tvStarted=SDL_GetTicks64();
    m.attached=false;
    m.launchId=request->game;
    m.pollAt=0;
    return true;
}
static void leaveTV(SDL_Window* window)
{
    if(!m.inTV)return;
    publishGame(window,0,0);
    m.publishedPid=m.rate=0;
    m.tv.restore(window);
    m.inTV=m.tvPoll=false;
    m.pause={};
    m.launchId.clear();
}
void tick(App& app,SDL_Window* window)
{
    auto now=SDL_GetTicks64();
    finish(app);
    if(now>=m.checkAt){
        m.checkAt=now+450;
        if(requestLibrary(app,window))now=SDL_GetTicks64();
    }
    if(m.inTV && m.publishedPid!=gamePid(app)){
        m.publishedPid=gamePid(app);
        publishGame(window,m.publishedPid,m.rate);
        if(!m.publishedPid)m.rate=0;
    }
    if(m.inTV && now>=m.retryPauseAt){
        // The emulator can still be creating its window when the TV drops.
        m.pause.deliver(gamePid(app),app.introPending());
        m.retryPauseAt=now+500;
    }
    if(m.inTV && !app.emulatorRunning() && !app.introPending()){
        const auto age=sessionAge(now,m.tvStarted);
        if(age>3000 && ((m.attached && !m.status.value("streaming",false) &&
            (m.sawStream||age>20000)) ||
            (!m.attached && !m.pending() && age>20000)))leaveTV(window);
        if(!m.launchId.empty()&&!app.busy()){
            auto id=std::move(m.launchId);
            m.launchId.clear();
            for(size_t i=0;i<app.consoles().size();i++){
                auto& c=app.consoles()[i];
                for(const auto& g:c.games)if(gameId(c.console.id,paths::toUtf8(g.path))==id){
                    app.play(i,&g);return;
                }
            }
        }
    }
    if(m.initialized && (m.inTV || now-m.lastView<1500) && m.installed && !m.pending() && now>=m.pollAt)
        submit({{"action","status"}});
}
void shutdown(SDL_Window* window){
    leaveTV(window);
    if(m.pending())m.task.wait();
    m.pin.fill(0);
    emblem.clear();
}
bool tvActive(){return m.inTV;}
void gameStarted(const std::string& console,const std::string& path)
{
    m.rate=gameRate(console,fs::u8path(path));
}
void showSettings(){m.opening=true;}
bool previewSettings(){bool p=m.opening;m.opening=false;return p;}
bool takeLibraryFocus(){bool f=m.focus;m.focus=false;return f;}

static void pairPanel()
{
    ImGui::SeparatorText("Pair with Moonlight");
    if(!m.active){ImGui::TextDisabled("Turn on streaming to accept pairing requests.");return;}
    if(m.request.empty())ImGui::TextWrapped("Choose Add PC on your TV and enter %s. The TV will display a four-digit PIN.",
        m.status.value("address","").c_str());
    else {
        auto& item=m.status["pending"].front();
        ImGui::Text("Request from %s   %s",item.value("name","Moonlight").c_str(),item.value("address","").c_str());
        ImGui::SetNextItemWidth(px(138));
        ImGui::InputTextWithHint("##pin","TV PIN",m.pin.data(),m.pin.size(),ImGuiInputTextFlags_CharsDecimal|ImGuiInputTextFlags_Password);
        ImGui::SameLine();
        ImGui::BeginDisabled(std::strlen(m.pin.data())!=4 || !std::all_of(m.pin.begin(),m.pin.begin()+4,[](char c){return c>='0'&&c<='9';}));
        if(ImGui::Button("Pair device")){
            submit({{"action","pair"},{"id",m.request},{"pin",std::string(m.pin.data())}});
            m.pin.fill(0);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if(ImGui::Button("Decline"))submit({{"action","deny"},{"id",m.request}});
        for(int n=0;n<=10;n++){
            if(n)ImGui::SameLine();
            const auto label=n==10?"Erase":std::to_string(n);
            if(ImGui::Button(label.c_str(),ImVec2(px(n==10?68:34),px(34)))){
                auto count=std::strlen(m.pin.data());
                if(n==10){if(count)m.pin[--count]=0;}
                else if(count<4)m.pin[count]=char('0'+n);
            }
        }
    }
    ImGui::SeparatorText("Paired devices");
    if(m.status["clients"].empty())ImGui::TextDisabled("No paired devices.");
    for(auto& client:m.status["clients"]){
        auto id=client.value("uuid","");
        ImGui::PushID(id.c_str());
        ImGui::Text("%s   %s",client.value("name","Moonlight").c_str(),client.value("connected",false)?"Connected":"Paired");
        ImGui::SameLine();
        if(m.forget==id){
            if(ImGui::Button("Confirm removal")){submit({{"action","forget"},{"id",id}});m.forget.clear();}
            ImGui::SameLine();
            if(ImGui::Button("Cancel"))m.forget.clear();
        }else if(ImGui::Button("Forget"))m.forget=id;
        ImGui::PopID();
    }
}
void settings(App& app)
{
    load();
    m.lastView=SDL_GetTicks64();
    gap(10);
    if(!emblem.texture)emblem.load(paths::exeDir()/"assets"/"helios.png",128);
    if(emblem.texture){
        auto at=ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddImage(emblem.texture,at,ImVec2(at.x+px(60),at.y+px(60)));
        ImGui::Dummy(ImVec2(px(60),px(60)));
        ImGui::SameLine(0,px(12));
    }
    ImGui::BeginGroup();
    text(Face::GameTitle,brand::product);
    if(m.busy())ImGui::TextDisabled("%s",m.action=="start"?"Starting the video encoder…":m.action=="install"?"Checking and installing the Windows package…":"Working…");
    else if(!m.installed)ImGui::TextDisabled("Windows service not installed");
    else if(!m.attached)ImGui::TextDisabled("Connecting to the local service…");
    else if(!m.active)ImGui::TextDisabled("Windows service ready   /   Streaming off");
    else ImGui::Text("%s   /   %s",m.status.value("streaming",false)?"Streaming":"Ready for Moonlight",m.status.value("address","").c_str());
    ImGui::EndGroup();
    if(!m.message.empty())ImGui::TextWrapped("%s",m.message.c_str());
    gap(8);
    ImGui::BeginDisabled(m.busy());
    if(m.installed){
        ImGui::SeparatorText("Home network");
        ImGui::BeginDisabled(m.active);
        float w=std::min(px(390),ImGui::GetContentRegionAvail().x*.64f);
        ImGui::SetNextItemWidth(w);
        if(ImGui::BeginCombo("Connection",m.addresses[m.adapter].second.c_str())){
            for(size_t i=0;i<m.addresses.size();i++){
                if(ImGui::Selectable(m.addresses[i].second.c_str(),int(i)==m.adapter))m.adapter=int(i);
                if(int(i)==m.adapter)ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::SetNextItemWidth(w);
        const char* labels[]={"15 Mbps   /   Low bandwidth","25 Mbps   /   Balanced","50 Mbps   /   High quality"};
        if(ImGui::Combo("Quality limit",&m.quality,labels,3))save();
        ImGui::SetNextItemWidth(w);
        const char* modes[]={"Arcadia only","Bookmarks","Recently played"};
        if(ImGui::Combo("Moonlight game tiles",&m.policy,modes,3))save();
        ImGui::EndDisabled();
        if(m.active)ImGui::TextDisabled("Stop streaming to change the connection or refresh tiles.");
        else if(m.policy)ImGui::TextDisabled("Up to six games from installed emulators appear alongside Arcadia.");
        else if(!m.adapter)ImGui::TextDisabled("Choose your home network to connect a TV.");
        ImGui::TextWrapped(m.status.value("gameAudio",false)
            ? "Shares the entire display and game audio only. The library is silent. Only allow devices you trust."
            : "Shares the entire display. Older hosts and Desktop mode include system audio. Only allow devices you trust.");
        gap(6);
        ImGui::BeginDisabled(!m.ready || !m.attached);
        if(button("stream-power",Icon::Play,m.active?"Stop streaming":"Start streaming",ImVec2(px(223),px(41)),Surface::Primary)){
            if(m.active)submit({{"action","stop"}});
            else {
                save();
                submit({{"action","start"},{"address",m.addresses[m.adapter].first},{"bitrate",rates[m.quality]},
                       {"tiles",policies[m.policy]},{"desktop",false}},libraryTiles(app));
            }
        }
        ImGui::EndDisabled();
        if(!m.active){
            ImGui::SameLine();
            if(ImGui::Button("Refresh network")){
                m.addresses=adapters();
                m.adapter=0;
                m.driver=driverInstalled();
            }
        }
        gap(9);
        pairPanel();
    }
    ImGui::SeparatorText("Windows setup");
    if(m.installed)ImGui::TextDisabled("Host %s    /    %s",m.status.value("version","").c_str(),
        m.driver?"Virtual Xbox controller installed":"Virtual Xbox controller driver not detected");
    else ImGui::TextWrapped("Install the Windows host once to stream your library to Moonlight.");
    ImGui::BeginDisabled(m.active || app.busy());
    if(ImGui::Button(m.installed?"Check and install update":"Install streaming host"))submit({{"action","install"}});
    if(m.installed && !m.driver){
        ImGui::SameLine();
        if(ImGui::Button("Install controller driver"))submit({{"action","driver"}});
    }
    ImGui::EndDisabled();
    ImGui::EndDisabled();
}
} // namespace streaming
#else
namespace streaming {
void settings(App&){}
void tick(App&,SDL_Window*){}
void shutdown(SDL_Window*){}
bool takeLibraryFocus(){return false;}
bool previewSettings(){return false;}
void showSettings(){}
}
#endif
