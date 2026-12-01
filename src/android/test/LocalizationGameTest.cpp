#include "stdafx.h"
#include "MCTest.h"
#include "TestGame.h"
#include "Localization.h"
#include "gui/MCBitmapFont.h"
#include "gui/MCGuiFont.h"
#include "gui/MCTextCodec.h"
#include "lib/MCFile.h"
#include "logistics/MCMainMenu.h"
#include "logistics/MCMissionLogisticsBridge.h"
#include "logistics/MCUnitLimits.h"
#include "main/MCGamePaths.h"
#include "main/MCLogistics.h"
#include "main/MCLogWarriorList.h"
#include "main/MCMissionGlobals.h"
#include "platform/MCFileSystem.h"
#include "platform/MCDisplay.h"
#include "platform/MCInput.h"

namespace {
std::shared_ptr<const mcloc::Package> Prepare() {
    auto zip=MCTest::Option("localization"); REQUIRE(zip);
    auto work=MCTest::Option("work"); REQUIRE(work);
    std::string error;
    auto pack=mcloc::Package::Import(MCFileSystem::FromUtf8(*zip),MCFileSystem::FromUtf8(*work)/"packages",error);
    REQUIRE(pack);
    auto run=pack->PrepareRun(MCFileSystem::FromUtf8(*work)/"runs",error); REQUIRE(run);
    REQUIRE(mcloc::ActivatePrepared(run->Root(),error));
    return run;
}
void Boot() {
    REQUIRE(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER,"dummy",SDL_HINT_OVERRIDE));
    REQUIRE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER,"dummy",SDL_HINT_OVERRIDE));
    REQUIRE(MCTestGame::Available());
    REQUIRE(MCTestGame::StartLogistics([] { MCFileSystem::SetUserRoot(MCFileSystem::GameRoot()); }));
}
void Shot(const char* name) {
    for(int i=0;i<8;++i) MCTestGame::RunFrame(1.0f/15);
    const auto root=MCFileSystem::FromUtf8(*MCTest::Option("work"));
    std::filesystem::create_directories(root/"screenshots");
    REQUIRE(MCInput::Display()->SaveShownScreenshot(root/"screenshots"/name).has_value());
}
void Write(const std::filesystem::path& path,std::string_view bytes) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream stream(path,std::ios::binary);stream<<bytes;REQUIRE(bool(stream));
}
std::string Read(const std::filesystem::path& path) {
    std::ifstream file(path,std::ios::binary);return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
}
}

TEST_CASE_ISOLATED("Localization file routing and deletion") {
    auto run=Prepare();
    auto root=MCFileSystem::FromUtf8(*MCTest::Option("work"))/"routing";
    MCFileSystem::SetGameRoot(root/"data");MCFileSystem::SetUserRoot(root/"user");
    for(bool same : {false,true}) {
        MCFileSystem::SetUserRoot(same?root/"data":root/"user");
        auto user=MCFileSystem::UserRoot();
        Write(root/"data/data/savegame/player.sav","base save");
        Write(user/"data/savegame/player.sav","user save");
        REQUIRE(Read(MCFileSystem::Resolve("data/savegame/player.sav"))=="user save");
        REQUIRE(MCFileSystem::ResolveWrite("data/savegame/player.sav")==user/"data/savegame/player.sav");
        for(const char* suffix : {"pkk","sol","mpk"}) {
            auto name=std::string("data/savegame/new.")+suffix;
            Write(root/"data"/name,"base state");Write(user/name,"user state");
            auto target=MCFileSystem::ResolveWrite(name);REQUIRE(target==*run->WritableFile(name));
            MCFile file;REQUIRE(file.Create(name)==0);
            const std::array<uint8_t,4> bytes={'r','u','n','!'};REQUIRE(file.Write(bytes)==4);file.Close();
            REQUIRE(Read(MCFileSystem::Resolve(name))=="run!");
            auto copy=std::string("data/savegame/copied.")+suffix;
            REQUIRE(MCFileSystem::CopyFile(name,copy));
            REQUIRE(Read(MCFileSystem::Resolve(copy))=="run!");
            auto renamed=std::string("data/savegame/renamed.")+suffix;
            REQUIRE(MCFileSystem::RenameFile(name,renamed));
            REQUIRE(!MCFileSystem::Exists(name));
            REQUIRE(file.Open(name)!=0); // No archive fallback after deletion.
            REQUIRE(MCFileSystem::RemoveSave(renamed));
            REQUIRE(!MCFileSystem::Exists(renamed));
            REQUIRE(Read(user/name)=="user state");
            REQUIRE(MCFileSystem::RemoveFile(copy));
            const auto names=MCFileSystem::FindFiles(std::string("data/savegame/*.")+suffix);
            REQUIRE(std::ranges::find(names,std::string("new.")+suffix)==names.end());
        }
        Write(user/"root.PKK","base root");
        REQUIRE(MCFileSystem::RemoveFile("ROOT.pkk"));
        REQUIRE(std::ranges::none_of(MCFileSystem::FindFiles("*.pkk"),[](const std::string& name){return MCPort::StrICmp(name,"root.pkk")==0;}));
        Write(run->Root()/"game/blocked","not a directory");
        Write(user/"blocked/fail.pkk","keep external file");
        MCFile blocked;REQUIRE(blocked.Create("blocked/fail.pkk")!=0);
        REQUIRE(Read(user/"blocked/fail.pkk")=="keep external file");
        REQUIRE(MCFileSystem::ResolveWrite("PREFS.CFG").parent_path()==user);
        REQUIRE(MCFileSystem::RemoveSave("data/savegame/player.sav"));
        REQUIRE(!MCFileSystem::Exists("data/savegame/player.sav"));
    }
}

TEST_CASE_ISOLATED("Localized logistics writes Chinese PKK and external SAV") {
    auto run=Prepare();Boot();
    REQUIRE(MCBitmapFont::Available());
    REQUIRE(MCBitmapFont::Contains(0x4e2d));
    REQUIRE(MCText::Prefix("中文",4)==3);
    REQUIRE(MCText::Prefix("中文",2)==0);
    Shot("menu.bmp");
    NewCampaign();Shot("briefing.bmp");
    auto log=GlobalLog();REQUIRE(log);
    REQUIRE(!log->WarriorList->Warriors.empty());
    const auto callsign=log->WarriorList->Warriors.front()->Callsign;
    REQUIRE(std::ranges::any_of(callsign,[](unsigned char c){return c>=0x80;}));
    ResourcePoints+=37;
    const auto points=ResourcePoints;
    const auto name=GamePath(SavePath,"start1",".pkk");
    REQUIRE(MCMissionLogisticsBridge::LogisticsStartingFitWriter("start1",false)==0);
    REQUIRE(MCFileSystem::Resolve(name)==*run->WritableFile(name));
    ResourcePoints=0;
    REQUIRE(log->LoadCampaign("start1",".pkk",true,false)==0);
    REQUIRE(ResourcePoints==points);
    REQUIRE(log->WarriorList->Warriors.front()->Callsign==callsign);
    REQUIRE(log->SaveCampaign("localization-roundtrip")==0);
    REQUIRE(MCFileSystem::Resolve(GamePath(SavePath,"localization-roundtrip",".sav"))==
            MCFileSystem::ResolveWrite(GamePath(SavePath,"localization-roundtrip",".sav")));
    const auto work=MCFileSystem::FromUtf8(*MCTest::Option("work"));
    Write(work/"callsign.txt",callsign);Write(work/"points.txt",std::to_string(points));
    Shot("saved.bmp");
}

TEST_CASE_ISOLATED("Localized SAV survives a fresh engine run") {
    auto run=Prepare();Boot();
    REQUIRE(GlobalLog()->LoadCampaign("localization-roundtrip",".sav",false,true)==0);
    const auto work=MCFileSystem::FromUtf8(*MCTest::Option("work"));
    REQUIRE(ResourcePoints==std::stoi(Read(work/"points.txt")));
    REQUIRE(GlobalLog()->WarriorList->Warriors.front()->Callsign==Read(work/"callsign.txt"));
    GlobalLog()->SetUpBriefingScreen(false);
    Shot("reloaded.bmp");
}
