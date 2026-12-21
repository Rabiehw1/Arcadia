// SPDX-License-Identifier: GPL-2.0-or-later
#include "streaming-windows.h"
#include "streaming-brand.h"
#include "install.h"
#include "sha256.h"
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <aclapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <wincrypt.h>
#include <array>
#include <atomic>
#include <charconv>
#include <string_view>
#include <memory>
#include <stdexcept>

namespace streaming {
using Microsoft::WRL::ComPtr;
using Handle=std::unique_ptr<void,decltype(&CloseHandle)>;
using Service=std::unique_ptr<std::remove_pointer_t<SC_HANDLE>,decltype(&CloseServiceHandle)>;

fs::path hostProfile()
{
    PWSTR local=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local)))return {};
    auto home=fs::path(local)/brand::data;
    CoTaskMemFree(local);
    return home;
}

Addresses adapters()
{
    Addresses result{{"127.0.0.1","This PC only"}};
    ULONG count=16384;
    std::vector<unsigned char> bytes(count);
    for(int i=0;i<3;i++) {
        auto list=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(bytes.data());
        auto status=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,
                nullptr,list,&count);
        if(status==ERROR_BUFFER_OVERFLOW){bytes.resize(count);continue;}
        if(status!=NO_ERROR)break;
        for(auto adapter=list;adapter;adapter=adapter->Next){
            if(adapter->OperStatus!=IfOperStatusUp ||
               (adapter->IfType!=IF_TYPE_ETHERNET_CSMACD && adapter->IfType!=IF_TYPE_IEEE80211))continue;
            for(auto addr=adapter->FirstUnicastAddress;addr;addr=addr->Next) {
                if(addr->Address.lpSockaddr->sa_family!=AF_INET)continue;
                const auto& v=reinterpret_cast<sockaddr_in*>(addr->Address.lpSockaddr)->sin_addr.S_un.S_un_b;
                if(v.s_b1!=10 && !(v.s_b1==192 && v.s_b2==168) && !(v.s_b1==172 && v.s_b2>=16 && v.s_b2<=31))continue;
                auto ip=std::to_string(v.s_b1)+"."+std::to_string(v.s_b2)+"."+std::to_string(v.s_b3)+"."+std::to_string(v.s_b4);
                result.emplace_back(ip,paths::toUtf8(adapter->FriendlyName)+"   "+ip);
            }
        }
        break;
    }
    return result;
}

// Use identification level only. Verify the local pipe owner before transmitting a PIN.
static Handle connect()
{
    DWORD session;
    if(!ProcessIdToSessionId(GetCurrentProcessId(),&session))throw std::runtime_error("No Windows session.");
    const std::wstring pipe=std::wstring(L"\\\\.\\pipe\\")+brand::service+L"-"+std::to_wstring(session);
    HANDLE raw=INVALID_HANDLE_VALUE;
    for(int n=0;n<3;n++){
        raw=CreateFileW(pipe.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED|SECURITY_SQOS_PRESENT|SECURITY_IDENTIFICATION,nullptr);
        if(raw!=INVALID_HANDLE_VALUE)break;
        if(GetLastError()!=ERROR_PIPE_BUSY || !WaitNamedPipeW(pipe.c_str(),1300))break;
    }
    if(raw==INVALID_HANDLE_VALUE)throw std::runtime_error("The local service is unavailable. Check the Windows account and service.");
    Handle h(raw,CloseHandle);
    PSID owner=nullptr;
    PSECURITY_DESCRIPTOR sd=nullptr;
    auto status=GetSecurityInfo(h.get(),SE_KERNEL_OBJECT,OWNER_SECURITY_INFORMATION,&owner,nullptr,nullptr,nullptr,&sd);
    bool trusted=status==ERROR_SUCCESS && owner && (IsWellKnownSid(owner,WinLocalSystemSid)||IsWellKnownSid(owner,WinBuiltinAdministratorsSid));
    if(sd)LocalFree(sd);
    if(!trusted)throw std::runtime_error("Windows could not verify the local service.");
    return h;
}

static DWORD transfer(HANDLE h, bool write, void* data, DWORD count)
{
    Handle complete(CreateEventW(nullptr,TRUE,FALSE,nullptr),CloseHandle);
    if(!complete)throw std::runtime_error("Windows could not prepare the host request.");
    OVERLAPPED op{};op.hEvent=complete.get();
    DWORD done=0;
    BOOL ok=write?WriteFile(h,data,count,&done,&op):ReadFile(h,data,count,&done,&op);
    if(!ok && GetLastError()==ERROR_IO_PENDING){
        if(WaitForSingleObject(op.hEvent,47000)!=WAIT_OBJECT_0){
            CancelIoEx(h,&op);
            GetOverlappedResult(h,&op,&done,TRUE);
            throw std::runtime_error("The host timed out.");
        }
        ok=GetOverlappedResult(h,&op,&done,FALSE);
    }
    if(!ok||!done)throw std::runtime_error("The host closed the connection.");
    return done;
}

Json hostRequest(const Json& request)
{
    auto h=connect();
    auto message=request.dump()+"\n";
    if(message.size()>512*1024)throw std::runtime_error("The game tiles exceed the host limit.");
    size_t off=0;
    while(off<message.size())off+=transfer(h.get(),true,message.data()+off,DWORD(message.size()-off));
    SecureZeroMemory(message.data(),message.size());
    std::string response;
    char chunk[8192];
    while(response.find('\n')==std::string::npos){
        response.append(chunk,transfer(h.get(),false,chunk,sizeof(chunk)));
        if(response.size()>1024*1024)throw std::runtime_error("Invalid host response.");
    }
    auto result=Json::parse(response);
    if(!result.is_object() || !result.value("ok",false))
        throw std::runtime_error(result.value("error","The request expired or was declined."));
    return result;
}

static Service service(const wchar_t* name,DWORD rights)
{
    Service scm(OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT),CloseServiceHandle);
    return Service(scm?OpenServiceW(scm.get(),name,rights):nullptr,CloseServiceHandle);
}
bool serviceInstalled(){return bool(service(brand::service,SERVICE_QUERY_STATUS));}
bool driverInstalled(){return bool(service(L"ViGEmBus",SERVICE_QUERY_STATUS));}

// A user must explicitly choose installation and approve Windows elevation.
static void setup(const fs::path& file,const std::wstring& args)
{
    SHELLEXECUTEINFOW info{};
    info.cbSize=sizeof(info);
    info.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
    info.lpVerb=L"runas";
    info.lpFile=file.c_str();
    info.lpParameters=args.c_str();
    info.nShow=args.empty()?SW_SHOWNORMAL:SW_HIDE;
    if(!ShellExecuteExW(&info) || !info.hProcess)
        throw std::runtime_error("Windows setup was cancelled or could not start.");
    Handle p(info.hProcess,CloseHandle);
    DWORD code=0;
    if(WaitForSingleObject(p.get(),300000)!=WAIT_OBJECT_0 || !GetExitCodeProcess(p.get(),&code) || (code && code!=3010))
        throw std::runtime_error("Setup did not complete. Check Windows permissions.");
}

static fs::path serviceImage(SC_HANDLE svc)
{
    DWORD needed=0;
    QueryServiceConfigW(svc,nullptr,0,&needed);
    std::vector<unsigned char> bytes(needed);
    auto config=reinterpret_cast<QUERY_SERVICE_CONFIGW*>(bytes.data());
    if(!needed || !QueryServiceConfigW(svc,config,needed,&needed))
        throw std::runtime_error("Could not read the installed Helios service path.");
    std::wstring image=config->lpBinaryPathName;
    if(image.size()>2 && image.front()==L'"' && image.back()==L'"')
        return image.substr(1,image.size()-2);
    throw std::runtime_error("The installed Helios service has an unexpected path.");
}

static std::array<unsigned,3> imageVersion(const fs::path& image)
{
    DWORD ignored=0;
    auto size=GetFileVersionInfoSizeW(image.c_str(),&ignored);
    std::vector<unsigned char> data(size);
    void* value=nullptr;
    UINT bytes=0;
    if(!size || !GetFileVersionInfoW(image.c_str(),0,size,data.data()) ||
       !VerQueryValueW(data.data(),L"\\",&value,&bytes) || bytes<sizeof(VS_FIXEDFILEINFO))
        throw std::runtime_error("Could not read the installed Helios version.");
    auto version=static_cast<const VS_FIXEDFILEINFO*>(value);
    if(version->dwSignature!=0xfeef04bd)
        throw std::runtime_error("The installed Helios version is invalid.");
    // Helios splits the release patch into its base-100 quotient and remainder.
    return {HIWORD(version->dwFileVersionMS),LOWORD(version->dwFileVersionMS),
            100u*HIWORD(version->dwFileVersionLS)+LOWORD(version->dwFileVersionLS)};
}

static std::array<unsigned,3> releaseVersion(std::string_view text)
{
    std::array<unsigned,3> version{};
    for(size_t i=0;i<3;i++){
        auto separator=text.find('.');
        auto part=text.substr(0,separator);
        if(part.empty())
            throw std::runtime_error("The Helios release version is invalid.");
        auto parsed=std::from_chars(part.data(),part.data()+part.size(),version[i]);
        if(parsed.ec!=std::errc{} || parsed.ptr!=part.data()+part.size() ||
           version[i]>(i<2?65535u:6553599u) || ((i<2)!=(separator!=text.npos)))
            throw std::runtime_error("The Helios release version is invalid.");
        if(i<2)text.remove_prefix(separator+1);
    }
    return version;
}

bool serviceUpdateAvailable(std::string_view version)
{
    const auto latest=releaseVersion(version);
    Service scm(OpenSCManagerW(nullptr,nullptr,SC_MANAGER_CONNECT),CloseServiceHandle);
    if(!scm)throw std::runtime_error("Could not access Windows Service Control Manager.");
    Service svc(OpenServiceW(scm.get(),brand::service,SERVICE_QUERY_CONFIG),CloseServiceHandle);
    if(!svc && GetLastError()!=ERROR_SERVICE_DOES_NOT_EXIST)
        throw std::runtime_error("Could not read the installed Helios service.");
    return !svc || imageVersion(serviceImage(svc.get()))<latest;
}

bool install(bool driver)
{
    if(driver){
        if(driverInstalled())return false;
        auto svc=service(brand::service,SERVICE_QUERY_CONFIG);
        if(!svc)throw std::runtime_error("Install the streaming service first.");
        auto file=serviceImage(svc.get()).parent_path()/"controller"/brand::driver;
        std::string digest;
        if(!Sha256::file(file,digest)||digest!=brand::driverHash)throw std::runtime_error("Controller installer verification failed.");
        setup(file,L"");
        return true;
    }
    Console c;
    c.id=brand::id;c.name=brand::product;c.emulator=brand::name;c.repo=brand::repository;
    c.package=brand::package;c.exe=brand::executable;
    Release release;
    std::string error;
    if(!latestRelease(c,release,error))throw std::runtime_error(error);
    if(!serviceUpdateAvailable(release.version))return false;
    const auto latest=releaseVersion(release.version);

    std::atomic<bool> cancel{false};
    if(!installRelease(c,release,[](const std::string&,float){},cancel,error))throw std::runtime_error(error);
    auto state=loadState(c);
    if(!state.current)throw std::runtime_error("No verified package is available.");
    auto dir=installDir(c,*state.current);
    auto file=dir/"helios-setup.exe";
    auto installerHandle=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    Handle installer(installerHandle==INVALID_HANDLE_VALUE?nullptr:installerHandle,CloseHandle);
    BY_HANDLE_FILE_INFORMATION info{};
    if(!installer || !GetFileInformationByHandle(installer.get(),&info) ||
       (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))
        throw std::runtime_error("The Helios release does not include the native Windows installer.");
    if(imageVersion(dir/"helios-service.exe")!=latest)
        throw std::runtime_error("The Helios service version does not match the release.");
    // Recheck in case another Arcadia window installed the release during the download.
    if(!serviceUpdateAvailable(release.version))return false;
    setup(file,L"--install");
    return true;
}

// Re-encode a local cover as a small PNG. Never hand a file path to the service.
std::string cover(const fs::path& input)
{
    if(input.empty() || !input.is_absolute() || input.native().rfind(L"\\\\",0)==0)return {};
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> dec;
    ComPtr<IWICBitmapFrameDecode> frame;
    UINT w=0,h=0;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
       FAILED(factory->CreateDecoderFromFilename(input.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&dec)) ||
       FAILED(dec->GetFrame(0,&frame)) || FAILED(frame->GetSize(&w,&h)) || !w || !h || uint64_t(w)*h>40000000)return {};
    for(UINT edge:{192u,128u}){
        UINT x=std::max(1u,UINT(uint64_t(w)*edge/std::max(w,h))),y=std::max(1u,UINT(uint64_t(h)*edge/std::max(w,h)));
        ComPtr<IWICBitmapScaler> scale;
        ComPtr<IWICBitmapEncoder> enc;
        ComPtr<IWICBitmapFrameEncode> out;
        ComPtr<IStream> stream;
        WICPixelFormatGUID fmt=GUID_WICPixelFormat24bppBGR;
        if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)) || FAILED(factory->CreateBitmapScaler(&scale)) ||
           FAILED(scale->Initialize(frame.Get(),x,y,WICBitmapInterpolationModeFant)) ||
           FAILED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&enc)) ||
           FAILED(enc->Initialize(stream.Get(),WICBitmapEncoderNoCache)) || FAILED(enc->CreateNewFrame(&out,nullptr)) ||
           FAILED(out->Initialize(nullptr)) || FAILED(out->SetSize(x,y)) || FAILED(out->SetPixelFormat(&fmt)) ||
           FAILED(out->WriteSource(scale.Get(),nullptr)) || FAILED(out->Commit()) || FAILED(enc->Commit()))continue;
        STATSTG stats{};
        if(FAILED(stream->Stat(&stats,STATFLAG_NONAME)) || stats.cbSize.QuadPart>54000)continue;
        std::vector<BYTE> data(stats.cbSize.LowPart);
        ULONG n=0;
        if(FAILED(stream->Seek({},STREAM_SEEK_SET,nullptr)) || FAILED(stream->Read(data.data(),DWORD(data.size()),&n)) || n!=data.size())continue;
        DWORD len=0;
        DWORD flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
        if(!CryptBinaryToStringA(data.data(),n,flags,nullptr,&len))continue;
        std::string text(len,'\0');
        if(CryptBinaryToStringA(data.data(),n,flags,text.data(),&len)){text.resize(len);return text;}
    }
    return {};
}
}
