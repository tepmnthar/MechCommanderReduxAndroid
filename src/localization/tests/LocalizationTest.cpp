#include "Localization.h"
#include "json.hpp"
#include "picosha2.h"
#include "miniz.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using Json = nlohmann::json;
void Check(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
std::string Read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
void Write(const fs::path& path, const std::string& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary); file << bytes;
    Check(bool(file), "test write failed");
}
void Zip(const fs::path& path, Json manifest, const std::map<std::string, std::string>& files) {
    mz_zip_archive zip{};
    Check(mz_zip_writer_init_file(&zip, path.string().c_str(), 0), "ZIP init");
    const auto text = manifest.dump();
    Check(mz_zip_writer_add_mem(&zip, "manifest.json", text.data(), text.size(), 6), "manifest write");
    for (const auto& file : files)
        Check(mz_zip_writer_add_mem(&zip, file.first.c_str(), file.second.data(), file.second.size(), 6), "payload write");
    Check(mz_zip_writer_finalize_archive(&zip), "ZIP finalize");
    mz_zip_writer_end(&zip);
}
int main(int argc, char** argv) {
    const auto root = fs::temp_directory_path() / ("mcg-localization-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        fs::create_directories(root);
        const std::map<std::string, std::string> payloads = {
            {"arbitrary/crew", "Callsign=Test Pilot"}, {"arbitrary/art", "test image"},
            {"arbitrary/text", R"({"entries":[{"id":1,"translation":"Test translation"},{"id":2,"translation":""}]})"}};
        Json resources = Json::array();
        for (const auto& file : payloads) {
            Json entry = {{"path", file.first}, {"sha256", picosha2::hash256_hex_string(file.second)}};
            if (file.first == "arbitrary/crew") { entry["kind"]="file"; entry["target"]="DATA/SAVEGAME/START1.PKK"; }
            if (file.first == "arbitrary/art") { entry["kind"]="packet"; entry["container"]="data/art/art.pak"; entry["member"]=1u; }
            if (file.first == "arbitrary/text") { entry["kind"]="strings"; entry["table"]="mcx"; entry["format"]="mcg-strings-json-v1"; }
            resources.push_back(entry);
        }
        Json manifest = {{"protocol","mcg-localization"},{"version",1},{"id","test"},{"title","Test package"},
            {"locale","en"},{"resources",resources}};
        Zip(root/"test.zip", manifest, payloads);
        std::string error;
        auto pack=mcloc::Package::Import(root/"test.zip",root/"cache",error);
        Check(bool(pack), error.c_str());
        Check(pack->Text("mcx",1)=="Test translation", "string translation");
        Check(pack->Text("mcx",2)=="", "empty translation must not fall back");
        Check(!pack->Text("mcx",3), "missing string fallback");
        auto first=pack->PrepareRun(root/"runs",error);
        Check(bool(first),error.c_str());
        auto opened=mcloc::Package::OpenPrepared(first->Root(),error);
        Check(bool(opened),error.c_str());
        Check(opened->Packet("DATA/ART/ART.PAK",1).has_value(),"prepared packet index");
        Check(opened->Text("mcx",1)=="Test translation","prepared string index");
        auto file=opened->WritableFile("data/savegame/start1.pkk");
        Check(file && Read(*file)=="Callsign=Test Pilot","seed PKK");
        Write(*file,"Callsign=Updated Pilot");
        Check(Read(*opened->File("DATA/SAVEGAME/START1.PKK"))=="Callsign=Updated Pilot","read own write");
        Check(Read(*pack->File("data/savegame/start1.pkk"))=="Callsign=Test Pilot","immutable source unchanged");
        auto second=pack->PrepareRun(root/"runs",error);
        Check(second && second->Root()!=first->Root(),"new launch gets distinct directory");
        Check(Read(*second->File("data/savegame/start1.pkk"))=="Callsign=Test Pilot","fresh launch restores seed");
        for (const char* name : {"data/savegame/new.PKK","data/savegame/new.SOL","data/savegame/new.MPK"}) {
            auto target=opened->WritableFile(name);Check(target.has_value(),"new writable extension");
            Write(*target,"new state");Check(opened->File(name)==target,"new files are discoverable");
            Check(opened->RemoveFile(name)&&opened->Hidden(name)&&!opened->File(name),"deletion hides lower layers");
            Write(*target,"recreated");Check(!opened->Hidden(name)&&opened->File(name)==target,"recreate after deletion");
        }
        Check(!opened->WritableFile("data/savegame/player.SAV"),"SAV remains external");
        Check(!opened->WritableFile("prefs.cfg"),"preferences remain persistent");
        Check(opened->RemoveFile("data/savegame/start1.pkk"),"delete seed");
        Check(opened->FilesIn("data/savegame").size()==3,"deleted seed absent from listing");
        auto movedManifest=manifest;
        std::map<std::string,std::string> movedPayloads;
        size_t index=0;
        for(auto& entry : movedManifest["resources"]) {
            const auto original=entry["path"].get<std::string>();
            const auto moved="different-layout/"+std::to_string(index++);
            movedPayloads[moved]=payloads.at(original);entry["path"]=moved;
        }
        Zip(root/"moved.zip",movedManifest,movedPayloads);
        auto moved=mcloc::Package::Import(root/"moved.zip",root/"cache",error);
        Check(bool(moved),error.c_str());
        auto movedRun=moved->PrepareRun(root/"runs",error);Check(bool(movedRun),error.c_str());
        Check(Read(*movedRun->File("data/savegame/start1.pkk"))=="Callsign=Test Pilot","rearranged PKK source");
        Check(Read(*movedRun->Packet("data/art/art.pak",1))=="test image","rearranged packet source");
        Check(movedRun->Text("mcx",1)==opened->Text("mcx",1),"rearranged text source");
        Write(*pack->File("data/savegame/start1.pkk"),"damaged cache");
        auto rebuilt=mcloc::Package::Import(root/"test.zip",root/"cache",error);
        Check(rebuilt && Read(*rebuilt->File("data/savegame/start1.pkk"))=="Callsign=Test Pilot","corrupt cache rebuild");
        fs::remove_all(root/"cache");
        rebuilt=mcloc::Package::Import(root/"test.zip",root/"cache",error);
        Check(bool(rebuilt),"cleared cache rebuild from preserved ZIP");
        Check(Read(*second->File("data/savegame/start1.pkk"))=="Callsign=Test Pilot","live run independent of cache removal");
        fs::create_directories(root/"incomplete/payload");Write(root/"incomplete/payload/partial","interrupted preparation");
        Check(mcloc::ActivatePrepared(second->Root(),error),"activation");
        Check(mcloc::IsActive(),"active text capability");
        Check(!mcloc::ActivatePrepared(root/"incomplete",error)&&mcloc::Active()->Root()==second->Root(),"failed activation preserves selection");
        auto invalid=manifest;
        invalid["resources"][1]["target"]="data/savegame/player.sav";invalid["resources"][1]["kind"]="file";
        Zip(root/"bad.zip",invalid,payloads);
        Check(!mcloc::Package::Import(root/"bad.zip",root/"cache",error),"SAV replacement rejected");
        invalid=manifest;invalid["resources"][0]["sha256"]=std::string(64,'0');Zip(root/"bad.zip",invalid,payloads);
        Check(!mcloc::Package::Import(root/"bad.zip",root/"cache",error),"bad hash rejected");
        invalid=manifest;invalid["resources"][1]["path"]="../outside";Zip(root/"bad.zip",invalid,payloads);
        Check(!mcloc::Package::Import(root/"bad.zip",root/"cache",error),"traversal rejected");
        invalid=manifest;invalid["resources"].push_back(resources[0]);Zip(root/"bad.zip",invalid,payloads);
        Check(!mcloc::Package::Import(root/"bad.zip",root/"cache",error),"duplicate logical target rejected");
        auto conflicting=payloads;conflicting["ARBITRARY/ART"]="different";Zip(root/"bad.zip",manifest,conflicting);
        Check(!mcloc::Package::Import(root/"bad.zip",root/"cache",error),"case-colliding ZIP paths rejected");
        invalid=manifest;invalid["resources"][0]["kind"]="addition";
        invalid["resources"][0]["role"]="font.bitmap";invalid["resources"][0]["format"]="truetype";
        Zip(root/"bad.zip",invalid,payloads);
        Check(!mcloc::Package::Import(root/"bad.zip",root/"cache",error),"unsupported font rejected");
        invalid["resources"][0]["format"]="mcz4";Zip(root/"bad.zip",invalid,payloads);
        Check(!mcloc::Package::Import(root/"bad.zip",root/"cache",error),"malformed MCZ4 rejected");
        mcloc::Deactivate();
        Check(!mcloc::IsActive(),"original text capability restored");
        if(argc>1) {
            auto actual=mcloc::Package::Import(fs::u8path(argv[1]),root/"actual",error);
            Check(bool(actual),error.c_str());auto run=actual->PrepareRun(root/"actual-runs",error);Check(bool(run),error.c_str());
            Check(bool(mcloc::Package::OpenPrepared(run->Root(),error)),error.c_str());
            std::cout<<"Validated external package "<<actual->Id()<<" "<<actual->Digest()<<"\n";
        }
        fs::remove_all(root);std::cout<<"PASS: package validation, prepared index, writable runs and fresh-launch isolation\n";
        return 0;
    } catch(const std::exception& ex) {
        std::cerr<<"FAIL: "<<ex.what()<<" (artifacts: "<<root<<")\n";return 1;
    }
}
