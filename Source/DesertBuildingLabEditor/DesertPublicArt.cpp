#include "DesertPublicArt.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "FileHelpers.h"
#include "UObject/Package.h"
#include "UObject/ObjectRedirector.h"

namespace
{
    const TCHAR* Section=TEXT("DesertBuildingLab.PublicArt");
    const TCHAR* Key=TEXT("Root");
    const TCHAR* RelativeStyle=TEXT("/Buildings/ExampleHouse/Styles/DA_ExampleHouse_Style.DA_ExampleHouse_Style");
    FString ConfigPath(){return FPaths::ProjectConfigDir()/TEXT("DesertBuildingLab.ini");}
    bool ValidRoot(const FString& Root)
    {
        return Root.StartsWith(TEXT("/Game/")) && !Root.EndsWith(TEXT("/")) &&
            !Root.Contains(TEXT("//")) && !Root.Contains(TEXT(".")) && !Root.Contains(TEXT("\\")) &&
            FPackageName::IsValidLongPackageName(Root+TEXT("/Asset"));
    }
    bool Nested(const FString& A,const FString& B){return A.StartsWith(B+TEXT("/"),ESearchCase::IgnoreCase);}
    IAssetRegistry& Registry(){return FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();}
    UObject* ResolveAssetAlias(const FString& Path)
    {
        // Loading UObject can return the redirector itself, particularly when it
        // was just authored in this session. Resolve the chain explicitly.
        UObject* Object=FindObject<UObjectRedirector>(nullptr,*Path);
        if(!Object) Object=LoadObject<UObject>(nullptr,*Path,nullptr,LOAD_NoWarn);
        TSet<UObject*> Visited;
        while(UObjectRedirector* Redirect=Cast<UObjectRedirector>(Object))
        {
            if(Visited.Contains(Redirect))return nullptr;
            Visited.Add(Redirect);Object=Redirect->DestinationObject;
        }
        return Object;
    }
    struct FKitEntry{FString Relative;FString Source;int64 Bytes=0;};
    FString AssetFile(const FString& Root,const FString& Relative)
    {
        return FPaths::ProjectContentDir()/Root.Mid(6)/Relative;
    }
    FString PackagePath(const FString& Root,const FString& Relative)
    {
        return Root+TEXT("/")+Relative.LeftChop(7); // .uasset
    }
    bool ReadEntries(TArray<FKitEntry>& Entries,FString& Message)
    {
        const TSharedPtr<IPlugin> Plugin=IPluginManager::Get().FindPlugin(TEXT("DesertBuildingLab"));
        if(!Plugin){Message=TEXT("找不到插件安装目录。");return false;}
        const FString Manifest=Plugin->GetBaseDir()/TEXT("Examples/manifest.json");
        FString Text;
        if(!FFileHelper::LoadFileToString(Text,*Manifest))
        {Message=TEXT("本安装不含 GitHub 公开样例清单；可使用内置或自定义 Style。");return false;}
        TSharedPtr<FJsonObject> Json;
        const TArray<TSharedPtr<FJsonValue>>* Files=nullptr;
        FString VirtualRoot;
        if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Json) || !Json.IsValid() ||
           !Json->TryGetStringField(TEXT("virtual_root"),VirtualRoot) || VirtualRoot!=DesertPublicArt::CanonicalRoot() ||
           !Json->TryGetArrayField(TEXT("files"),Files) || Files->IsEmpty())
        {Message=TEXT("公开美术清单无效；请重新同步完整仓库。");return false;}
        const FString Prefix=TEXT("Examples/Content/DesertBuildingLabOpenSource/");
        TSet<FString> Seen;
        for(const auto& Value:*Files)
        {
            const TSharedPtr<FJsonObject> Entry=Value->AsObject(); FString Relative; double Bytes=0;
            if(!Entry.IsValid() || !Entry->TryGetStringField(TEXT("path"),Relative) || !Relative.StartsWith(Prefix,ESearchCase::CaseSensitive) ||
               !Entry->TryGetNumberField(TEXT("bytes"),Bytes) || Bytes<=0)
            {Message=TEXT("公开美术文件清单不完整。");return false;}
            Relative=Relative.Mid(Prefix.Len());
            if(!Relative.EndsWith(TEXT(".uasset")) || Relative.Contains(TEXT("..")) || Relative.Contains(TEXT("\\")) || Relative.Contains(TEXT(":")) ||
                !FPackageName::IsValidLongPackageName(PackagePath(VirtualRoot,Relative)) || Seen.Contains(Relative.ToLower()))
            {Message=TEXT("公开美术文件路径无效或重复。");return false;}
            Seen.Add(Relative.ToLower());
            FKitEntry& Row=Entries.AddDefaulted_GetRef(); Row.Relative=Relative; Row.Source=Plugin->GetBaseDir()/Prefix/Relative; Row.Bytes=static_cast<int64>(Bytes);
            if(IFileManager::Get().FileSize(*Row.Source)!=Row.Bytes)
            {Message=TEXT("公开美术源文件缺失或大小错误：")+Relative;return false;}
        }
        return true;
    }
    bool MoveTree(const FString& From,const FString& To,FString& Message,bool bCheckOnly=false,const TSet<FString>* OnlyPackages=nullptr)
    {
        if(From.Equals(To,ESearchCase::IgnoreCase)) return true;
        if(!ValidRoot(From)||!ValidRoot(To)||Nested(From,To)||Nested(To,From))
        {Message=TEXT("请选择 Content 内不与当前目录互相包含的新文件夹。");return false;}
        IAssetRegistry& AR=Registry(); AR.ScanPathsSynchronous({From,To},true);
        TArray<FAssetData> Assets; AR.GetAssetsByPath(FName(*From),Assets,true);
        TArray<FAssetRenameData> Moves; TArray<FString> Expected;
        TArray<FString> OldPackages; TArray<UObject*> Objects;
        for(const FAssetData& Asset:Assets)
        {
            if(Asset.IsRedirector()) continue; // Keep redirects at former locations for unloaded references.
            const FString Old=Asset.PackageName.ToString();
            if(!Nested(Old,From)||(OnlyPackages&&!OnlyPackages->Contains(Old))) continue;
            const FString New=To+Old.Mid(From.Len());
            UObject* Object=Asset.GetAsset();
            if(!Object){Message=TEXT("读取资产失败，尚未迁移：")+Old;return false;}
            if(FPackageName::DoesPackageExist(New) || FindPackage(nullptr,*New))
            {
                const FString NewObject=New+TEXT(".")+Asset.AssetName.ToString();
                const FAssetData Target=AR.GetAssetByObjectPath(FSoftObjectPath(NewObject));
                // Unreal permits a move back into its own compatible redirector.
                if(!Target.IsRedirector()||ResolveAssetAlias(NewObject)!=Object)
                {Message=TEXT("目标存在同名资产，尚未迁移：")+New;return false;}
            }
            Moves.Emplace(Object,FPackageName::GetLongPackagePath(New),Asset.AssetName.ToString());
            Expected.Add(New); OldPackages.Add(Old); Objects.Add(Object);
        }
        if(Moves.IsEmpty()||bCheckOnly)return true;
        if(!FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get().RenameAssets(Moves))
        {Message=TEXT("Unreal 资产迁移未全部完成（请检查日志、源控制和目标目录）；未更新目录设置。保留已迁移文件和重定向，不删除任何资源。解决后重新执行同一迁移。");return false;}
        TArray<UPackage*> Save;
        for(UObject* Object:Objects) if(IsValid(Object)) Save.AddUnique(Object->GetOutermost());
        for(const FString& Old:OldPackages) if(UPackage* P=FindPackage(nullptr,*Old))
            if(P->IsDirty()&&FindObject<UObjectRedirector>(P,*FPackageName::GetShortName(Old))) Save.AddUnique(P);
        if(!UEditorLoadingAndSavingUtils::SavePackages(Save,true))
        {Message=TEXT("资产已移动但保存未完成；目录设置尚未更新。请处理保存错误后再试。");return false;}
        AR.ScanPathsSynchronous({From,To},true);
        for(const FString& Package:Expected) if(!FPackageName::DoesPackageExist(Package))
        {Message=TEXT("迁移后磁盘校验失败：")+Package;return false;}
        Message=FString::Printf(TEXT("已迁移 %d 项资产；保留旧地址重定向。"),Moves.Num());return true;
    }
    bool EnsureCanonicalAliases(const FString& Root,const TArray<FKitEntry>& Entries,FString& Message)
    {
        const FString Canonical=DesertPublicArt::CanonicalRoot();
        if(Root.Equals(Canonical,ESearchCase::IgnoreCase)) return true;
        TArray<UPackage*> Save;
        for(const FKitEntry& Entry:Entries)
        {
            const FString Old=PackagePath(Canonical,Entry.Relative), New=PackagePath(Root,Entry.Relative);
            const FString Name=FPackageName::GetShortName(Old);
            UObject* Destination=LoadObject<UObject>(nullptr,*(New+TEXT(".")+Name));
            if(!Destination){Message=TEXT("迁移后的资产无法加载：")+New;return false;}
            if(FPackageName::DoesPackageExist(Old))
            {
                if(ResolveAssetAlias(Old+TEXT(".")+Name)!=Destination)
                {Message=TEXT("旧地址未正确指向新资源：")+Old;return false;}
                continue;
            }
            // The normal asset move may omit redirects when it knows all CURRENT
            // referencers. Keep stable canonical aliases for future kit additions.
            UPackage* Package=CreatePackage(*Old);
            UObjectRedirector* Redirect=FindObject<UObjectRedirector>(Package,*Name);
            if(!Redirect)
            {
                if(FindObject<UObject>(Package,*Name)){Message=TEXT("旧地址仍有同名对象：")+Old;return false;}
                Redirect=NewObject<UObjectRedirector>(Package,*Name,RF_Public|RF_Standalone);
                Redirect->DestinationObject=Destination;
                FAssetRegistryModule::AssetCreated(Redirect);
            }
            else Redirect->DestinationObject=Destination;
            Package->MarkPackageDirty();Save.AddUnique(Package);
        }
        if(!Save.IsEmpty()&&!UEditorLoadingAndSavingUtils::SavePackages(Save,true))
        {Message=TEXT("旧地址重定向保存失败；请检查文件权限并重试。");return false;}
        Registry().ScanPathsSynchronous({Canonical},true);return true;
    }
    bool FinishPending(FConfigFile& Config,const TArray<FKitEntry>& Entries,FString& Message)
    {
        FString Pending;
        if(!Config.GetString(Section,TEXT("PendingRoot"),Pending)||Pending.IsEmpty())return true;
        const FString Old=DesertPublicArt::ManagedRoot();
        if(!ValidRoot(Pending)||!MoveTree(Old,Pending,Message)||!EnsureCanonicalAliases(Pending,Entries,Message))return false;
        Config.SetString(Section,Key,*Pending);Config.SetString(Section,TEXT("PendingRoot"),TEXT(""));Config.Dirty=true;
        if(!Config.Write(ConfigPath(),false)){Message=TEXT("配置写入失败，迁移待恢复；请检查 Config 文件权限后重试。");return false;}
        return true;
    }
}

FString DesertPublicArt::CanonicalRoot(){return TEXT("/Game/DesertBuildingLabOpenSource");}
FString DesertPublicArt::ManagedRoot()
{
    FConfigFile Config;Config.Read(ConfigPath());FString Root;
    if(Config.GetString(Section,Key,Root)&&ValidRoot(Root))return Root;
    return CanonicalRoot();
}
FString DesertPublicArt::StylePath(){return ManagedRoot()+RelativeStyle;}

bool DesertPublicArt::EnsureInstalled(FString& Message)
{
    TArray<FKitEntry> Entries;if(!ReadEntries(Entries,Message))return false;
    FConfigFile Config;Config.Read(ConfigPath());if(!FinishPending(Config,Entries,Message))return false;
    const FString Root=ManagedRoot(), Canonical=CanonicalRoot();
    IFileManager& FM=IFileManager::Get(); int32 Copied=0; TSet<FString> PendingPackages;
    // Existing saved assets may have been edited. Never replace them with bundled bytes.
    for(const FKitEntry& Entry:Entries)
    {
        const FString Target=AssetFile(Root,Entry.Relative), Original=AssetFile(Canonical,Entry.Relative);
        if(FM.FileExists(*Target))continue;
        if(!FM.FileExists(*Original))
        {
            FM.MakeDirectory(*FPaths::GetPath(Original),true);
            if(FM.Copy(*Original,*Entry.Source,false)!=COPY_OK || FM.FileSize(*Original)!=Entry.Bytes)
            {Message=TEXT("公开资源安装失败：")+Entry.Relative;return false;}
            ++Copied;
        }
        if(!Root.Equals(Canonical,ESearchCase::IgnoreCase))PendingPackages.Add(PackagePath(Canonical,Entry.Relative));
    }
    Registry().ScanPathsSynchronous({Canonical,Root},true);
    // Newly distributed packages retain their original package mount. Move them
    // through AssetTools to the selected directory; existing assets are never overwritten.
    if(!PendingPackages.IsEmpty() && !MoveTree(Canonical,Root,Message,false,&PendingPackages))return false;
    for(const FKitEntry& Entry:Entries)
    {
        const FString Package=PackagePath(Root,Entry.Relative);
        const FString Object=Package+TEXT(".")+FPackageName::GetShortName(Package);
        const FAssetData Data=Registry().GetAssetByObjectPath(FSoftObjectPath(Object));
        if(!Data.IsValid() || Data.IsRedirector())
        {
            UObject* Asset=LoadObject<UObject>(nullptr,*Object);
            if(!Asset||Asset->GetOutermost()->GetName()!=Package)
            {Message=TEXT("公开美术资源未完整加载：")+Package;return false;}
        }
    }
    if(!EnsureCanonicalAliases(Root,Entries,Message))return false;
    Message=FString::Printf(TEXT("公开美术已安装（%d 项，新增 %d 项）；目录：%s"),Entries.Num(),Copied,*Root);return true;
}

bool DesertPublicArt::Relocate(const FString& Requested,FString& Message)
{
    FString New=Requested.TrimStartAndEnd();New.RemoveFromEnd(TEXT("/"));
    if(!EnsureInstalled(Message))return false;
    const FString Old=ManagedRoot();
    if(!ValidRoot(New)||Nested(New,CanonicalRoot())||Nested(CanonicalRoot(),New)||Nested(New,Old)||Nested(Old,New))
    {Message=TEXT("请输入 /Game/ 下独立的文件夹，不能与现有目录互相包含。例如 /Game/MyArt/DesertBuildings。");return false;}
    if(New.Equals(Old,ESearchCase::IgnoreCase))return EnsureInstalled(Message);
    if(!MoveTree(Old,New,Message,true))return false;
    // The whole managed tree moves on later relocations. Do not adopt an
    // unrelated existing asset folder just because its filenames are distinct.
    TArray<FAssetData> Existing;
    Registry().GetAssetsByPath(FName(*New),Existing,true);
    for(const FAssetData& Asset:Existing) if(!Asset.IsRedirector())
    {Message=TEXT("请选择独立的空目录，目标内已有其他资产：")+Asset.PackageName.ToString();return false;}
    FConfigFile Config;Config.Read(ConfigPath());Config.SetString(Section,TEXT("PendingRoot"),*New);Config.Dirty=true;
    if(!Config.Write(ConfigPath(),false))
    {Message=TEXT("无法保存迁移记录，尚未移动资产；请检查 Config 文件权限。");return false;}
    return EnsureInstalled(Message);
}
