#include "../engine/campaign.h"
#include "../solver/transitions.h"
#include "../solver.h"
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <iostream>
#include <mutex>
#include <memory>
#include <algorithm>
#include <thread>
#include <shellapi.h>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
std::atomic<bool> stop{false}, cancel{false};

BOOL WINAPI OnInterrupt(DWORD signal) {
    if (signal != CTRL_C_EVENT && signal != CTRL_BREAK_EVENT) return FALSE;
    stop = true;
    cancel = true;
    return TRUE;
}

struct Result {
    std::string status = "Pending", detail, moves;
    long long ms = 0;
};

Result Run(const LevelDef& board, int seconds) {
    levels.assign(1,board);
    LoadLevel(0,nullptr);
    auto start = Clock::now();
    cancel = false;
    if (stop) return {"Cancelled"};
    std::mutex mutex;
    std::condition_variable done;
    bool finished = false;
    std::thread timer([&] {
        std::unique_lock<std::mutex> lock(mutex);
        if (!done.wait_until(lock,start+std::chrono::seconds(seconds),[&]{return finished;}))
            cancel = true;
    });
    std::string plan;
    Result r;
    try {
        plan = LogicSolver(currentState).NextSolution(&cancel);
    } catch (const std::exception& error) {
        r = {"Error",error.what()};
    } catch (...) {
        r = {"Error","Unexpected solver exception"};
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        finished = true;
    }
    done.notify_one();
    timer.join();
    if (stop) r = {"Cancelled"};
    else if (cancel || plan == "Logic Solver Timeout") r = {"Timeout",cancel ? "Time budget reached" : "Search limit reached"};
    else if (plan == "No Logic Solution") r = {"Unsolved","Search exhausted"};
    else if (r.status != "Error") {
        auto pos = plan.rfind("MOVES: ");
        GameState replay;
        if (pos == std::string::npos) r = {"Error","Missing move sequence"};
        else {
            auto moves = plan.substr(pos+7);
            if (ReplayConcreteMoves(currentState,moves,replay) && replay.hasWon)
                r = {"Solved",plan.substr(0,pos),moves};
            else r = {"Invalid","Replay did not win",moves};
        }
    }
    r.ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count();
    return r;
}

std::string Escape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c=='&') out+="&amp;";
        else if (c=='<') out+="&lt;";
        else if (c=='>') out+="&gt;";
        else if (c=='"') out+="&quot;";
        else out+=c;
    }
    return out;
}

void Report(const fs::path& path, const std::vector<CampaignEntry>& entries,
            const std::vector<Result>& results, int seconds, bool running, int workers, Clock::time_point start) {
    auto temp = path;
    temp += ".tmp";
    std::ofstream out(temp);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out << R"html(<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Campaign results</title>)html";
    if (running) out << "<script>setTimeout(()=>location.reload(),4000)</script>";
    out << R"html(<style>
body{background:#121822;color:#ecf1fa;font:15px/1.45 "Segoe UI",sans-serif;max-width:1180px;margin:36px auto;padding:0 24px}
h1{font-size:32px;margin:4px 0} h2{font-size:18px;margin:24px 0 9px;text-transform:capitalize}
small,p{color:#acbcd1} small{letter-spacing:2px;font-weight:bold}
section{display:grid;grid-template-columns:repeat(auto-fill,minmax(178px,1fr));align-items:start;gap:9px}
details,button{border:1px solid #35445a;background:#202b3a;border-radius:9px;color:inherit}
details{padding:11px 13px;border-top:3px solid var(--c);overflow-wrap:anywhere}summary{cursor:pointer;text-transform:capitalize;font-weight:600}
b{display:block;color:var(--c);font-size:13px;margin-top:6px;font-weight:500}
pre{white-space:pre-wrap;overflow-wrap:anywhere;font-size:12px}button{cursor:pointer;padding:8px 12px;margin:4px 5px 4px 0;font:inherit;color:var(--c)}
button[aria-pressed=true]{outline:2px solid currentColor}input{padding:10px;border-radius:8px;border:none;margin:6px 12px 6px 0}
.Solved{--c:#63dfa9}.Timeout{--c:#ffcb66}.Unsolved,.Error,.Invalid{--c:#ff8d94}.Unsupported,.Pending,.Cancelled{--c:#a3b2c4}.Running{--c:#6ecaff}
[hidden]{display:none}
</style><small>BABA SOLVER &nbsp; / &nbsp; LOGIC SEARCH</small><h1>)html";
    std::map<std::string,int> counts;
    for (auto& r : results) ++counts[r.status];
    int playable = int(results.size()) - counts["Unsupported"];
    out << counts["Solved"] << " of " << playable << " playable puzzles solved</h1><p>"
        << (running ? "Running" : stop ? "Stopped" : "Complete") << " &middot; " << seconds
        << " seconds per puzzle &middot; " << counts["Running"] << " of " << workers
        << " workers active &middot; " << std::chrono::duration_cast<std::chrono::seconds>(Clock::now()-start).count()
        << "s elapsed &middot; Every green result won on replay. Select a tile for details.</p>"
        << "<input type=search placeholder=\"Find a level\" aria-label=\"Find a level\">"
        << "<button data-filter=\"Playable\">Playable " << playable << "</button>";
    for (auto key : {"Solved","Unsolved","Timeout","Invalid","Error","Running","Pending","Cancelled","Unsupported"})
        if (counts[key]) out << "<button class=" << key << " data-filter=" << key << ">" << key << " " << counts[key] << "</button>";
    out << "<button data-filter=All>All " << entries.size() << "</button>";
    std::string world;
    for (size_t i=0;i<entries.size();++i) {
        auto& e=entries[i]; auto& r=results[i];
        if (!i || world!=e.world) {
            if (i) out << "</section></article>";
            world=e.world;
            out << "<article><h2>" << Escape(world) << "</h2><section>";
        }
        out << "<details id=\"tile" << i << "\" class=" << r.status << "><summary>";
        if (e.number>=0) out << e.number << " &nbsp; ";
        out << Escape(e.board.title) << "<b>" << r.status;
        if (r.status=="Solved") out << " &middot; " << r.moves.size() << " moves";
        if (r.ms) out << " &middot; " << r.ms/1000.0 << "s";
        out << "</b></summary><pre>" << Escape(e.id) << "\n" << Escape(r.detail) << "\n" << Escape(r.moves) << "</pre></details>";
    }
    out << R"html(</section></article><script>
const q=document.querySelector('input'),buttons=document.querySelectorAll('button');
let selected='Playable';
function filter(f){
 selected=f;
 for(const b of buttons)b.setAttribute('aria-pressed',b.dataset.filter===f);
 for(const a of document.querySelectorAll('article')){
  for(const t of a.querySelectorAll('details')){
   const ok=f==='All'||t.className===f||(f==='Playable'&&t.className!=='Unsupported');
   const name=a.querySelector('h2').textContent+' '+t.querySelector('summary').textContent;
   t.hidden=!ok||!name.toLowerCase().includes(q.value.toLowerCase());
  }
  a.hidden=!a.querySelector('details:not([hidden])');
 }
}
for(const b of buttons)b.onclick=()=>filter(b.dataset.filter);
q.oninput=()=>filter(selected);
const saved=history.state;
if(saved){
 q.value=saved.query;
 for(const id of saved.open){const tile=document.getElementById(id);if(tile)tile.open=true;}
 if([...buttons].some(b=>b.dataset.filter===saved.filter))selected=saved.filter;
}
filter(selected);
addEventListener('pagehide',()=>history.replaceState({query:q.value,filter:selected,
 open:[...document.querySelectorAll('details[open]')].map(t=>t.id)},''));
</script></html>)html";
    out.close();
    if (!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))
        throw std::runtime_error("Cannot update campaign results");
}

// The engine uses global board dimensions. Give each puzzle its own process
// and transfer only the board and result through a private shared mapping.
struct Exchange {
    int width, height, count;
    // Worker processes start with only built-ins. Send names and remap
    // imported IDs locally so installation and registration order don't matter.
    char nouns[TEXT_BABA][128];
    struct Piece { int cell, element; } pieces[128*128*32];
    long long ms;
    char status[32], detail[65536], moves[65536];
};

int Worker(HANDLE mapping, int seconds) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    std::cout.setstate(std::ios::failbit);
    auto data = static_cast<Exchange*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Exchange)));
    if (!data || data->width<1 || data->width>128 || data->height<1 || data->height>128 ||
        data->count<0 || data->count>std::size(data->pieces)) return 1;
    LevelDef board;
    board.width=data->width;
    board.height=data->height;
    int local[ELEMENT_COUNT]{};
    for (int i=1;i<ELEMENT_COUNT;++i)
        if (GetElementDef(i).type!=TYPE_NONE) local[i]=i;
    for (int i=COG+1;i<TEXT_BABA;++i) {
        if (!data->nouns[i][0]) continue;
        data->nouns[i][sizeof(data->nouns[i])-1]=0;
        int obj=RegisterNoun(data->nouns[i]);
        if (!obj) return 1;
        local[i]=obj;
        local[TEXT_BABA+i-1]=GetElementDef(obj).associatedId;
    }
    for (int i=0;i<data->count;++i) {
        auto piece=data->pieces[i];
        if (piece.cell<0 || piece.cell>=board.width*board.height || piece.element<1 ||
            piece.element>=ELEMENT_COUNT || !local[piece.element])
            return 1;
        board.objects.emplace_back(piece.cell,local[piece.element]);
    }
    auto r=Run(board,seconds);
    if (r.moves.size()>=sizeof(data->moves)) return 1;
    data->ms=r.ms;
    strcpy_s(data->status,r.status.c_str());
    strncpy_s(data->detail,r.detail.c_str(),_TRUNCATE);
    strcpy_s(data->moves,r.moves.c_str());
    UnmapViewOfFile(data);
    return 0;
}

constexpr ULONGLONG MiB=1024*1024;
ULONGLONG WorkerBudget() {
    MEMORYSTATUSEX info{sizeof(info)};
    if (!GlobalMemoryStatusEx(&info)) return 0;
    // Leave space for Windows in RAM and in the system commit budget.
    auto ram=info.ullAvailPhys>1536*MiB ? info.ullAvailPhys-1536*MiB : 0;
    auto commit=info.ullAvailPageFile>768*MiB ? info.ullAvailPageFile-768*MiB : 0;
    return (std::min)(ram,commit);
}

struct Job {
    HANDLE handle=CreateJobObjectW(nullptr,nullptr);
    ~Job() { if (handle) CloseHandle(handle); }
    void Configure() {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        auto& basic=limits.BasicLimitInformation;
        basic.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_PROCESS_MEMORY |
                         JOB_OBJECT_LIMIT_JOB_MEMORY;
        limits.ProcessMemoryLimit=1536*MiB;
        limits.JobMemoryLimit=(std::max)(256*MiB,WorkerBudget());
        if (!handle || !SetInformationJobObject(handle,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))
            throw std::runtime_error("Could not configure worker limits");
    }
};

struct Task {
    size_t index;
    HANDLE mapping=nullptr, process=nullptr;
    Exchange* data=nullptr;
    Clock::time_point started=Clock::now();

    explicit Task(size_t i):index(i) {}
    Task(const Task&)=delete;
    ~Task() {
        if (process) CloseHandle(process);
        if (data) UnmapViewOfFile(data);
        if (mapping) CloseHandle(mapping);
    }

    bool Launch(const LevelDef& board,int seconds,HANDLE job) {
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,&sa,PAGE_READWRITE,0,sizeof(Exchange),nullptr);
        if (!mapping) return false;
        data=static_cast<Exchange*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Exchange)));
        if (!data || board.objects.size()>std::size(data->pieces)) return false;
        data->width=board.width;
        data->height=board.height;
        data->count=int(board.objects.size());
        for (int i=COG+1;i<TEXT_BABA;++i) {
            const auto& def=GetElementDef(i);
            if (def.type!=TYPE_OBJECT) continue;
            if (def.name.size()>=sizeof(data->nouns[i])) return false;
            strcpy_s(data->nouns[i],def.name.c_str());
        }
        for (int i=0;i<data->count;++i)
            data->pieces[i]={board.objects[i].first,board.objects[i].second};

        wchar_t exe[MAX_PATH]{};
        auto length=GetModuleFileNameW(nullptr,exe,MAX_PATH);
        if (!length || length>=MAX_PATH) return false;
        std::wstring command=L"\""+std::wstring(exe)+L"\" --worker "+
            std::to_wstring(reinterpret_cast<uintptr_t>(mapping))+L" "+std::to_wstring(seconds);
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe,command.data(),nullptr,nullptr,TRUE,CREATE_SUSPENDED|CREATE_NO_WINDOW,
                            nullptr,nullptr,&si,&pi)) return false;
        process=pi.hProcess;
        SetHandleInformation(mapping,HANDLE_FLAG_INHERIT,0);
        bool ok=AssignProcessToJobObject(job,process) && ResumeThread(pi.hThread)!=DWORD(-1);
        CloseHandle(pi.hThread);
        if (!ok) TerminateProcess(process,1);
        return ok;
    }

    bool Poll(int seconds,Result& result) {
        auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-started).count();
        if (WaitForSingleObject(process,0)==WAIT_TIMEOUT) {
            if (!stop && elapsed<(seconds+3)*1000) return false;
            TerminateProcess(process,2);
            WaitForSingleObject(process,INFINITE);
            result={stop ? "Cancelled" : "Timeout",stop ? "Interrupted" : "Worker deadline reached",{},elapsed};
        } else {
            DWORD code=1;
            GetExitCodeProcess(process,&code);
            if (code || !data->status[0])
                result={"Error","Worker exited with code "+std::to_string(code),{},elapsed};
            else result={data->status,data->detail,data->moves,data->ms};
        }
        return true;
    }
};

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc==4 && std::wstring(argv[1])==L"--worker")
            return Worker(reinterpret_cast<HANDLE>(std::stoull(argv[2])),std::stoi(argv[3]));
        int seconds=10, workers=int((std::min)(6u,(std::max)(1u,std::thread::hardware_concurrency())));
        bool show=false;
        fs::path root=LR"(C:\Program Files (x86)\Steam\steamapps\common\Baba Is You)";
        int positional=0;
        for (int i=1;i<argc;++i) {
            std::wstring arg=argv[i];
            if (arg==L"--show") show=true;
            else if (arg==L"--workers" && i+1<argc) workers=std::stoi(argv[++i]);
            else if (arg.rfind(L"--",0)==0 || positional>=2)
                throw std::runtime_error("Usage: campaign_runner [seconds] [folder] [--workers N] [--show]");
            else if (positional++==0) seconds=std::stoi(arg);
            else root=arg;
        }
        if (seconds<1 || seconds>3600) throw std::runtime_error("Use 1 to 3600 seconds per level");
        if (workers<1 || workers>32) throw std::runtime_error("Use 1 to 32 workers");
        auto path=fs::absolute("campaign-results.html");
        auto guard=CreateMutexW(nullptr,FALSE,L"Local\\BabaSolverCampaignRunner");
        if (!guard || GetLastError()==ERROR_ALREADY_EXISTS) {
            if (show) MessageBoxW(nullptr,L"A campaign test is already running.",L"Campaign test",MB_OK);
            throw std::runtime_error("Cannot start another campaign test");
        }
        auto entries=ReadCampaign(root);
        std::vector<Result> results(entries.size());
        std::deque<size_t> pending;
        for (size_t i=0;i<entries.size();++i) {
            if (entries[i].reason.empty()) pending.push_back(i);
            else results[i]={"Unsupported",entries[i].reason};
        }
        Job job;
        job.Configure();
        SetConsoleCtrlHandler(OnInterrupt,TRUE);
        auto start=Clock::now();
        std::vector<std::unique_ptr<Task>> active;
        size_t total=pending.size(), tested=0, solved=0, peak=0;
        std::cerr << "Up to " << workers << " workers. Press Ctrl+C to stop and keep partial results.\n";
        while (!active.empty() || (!stop && !pending.empty())) {
            bool changed=false;
            for (auto it=active.begin();it!=active.end();) {
                size_t i=(*it)->index;
                if (!(*it)->Poll(seconds,results[i])) { ++it; continue; }
                if (results[i].status=="Solved") ++solved;
                std::cerr << ++tested << "/" << total << "  " << entries[i].board.title
                          << "  " << results[i].status << "  " << results[i].ms << " ms\n";
                it=active.erase(it);
                changed=true;
            }
            while (!stop && !pending.empty() && active.size()<workers) {
                // Leave headroom for the desktop and searches that are still growing.
                if (!active.empty() && WorkerBudget() < 256*(active.size()+1)*MiB) break;
                size_t i=pending.front();
                pending.pop_front();
                auto task=std::make_unique<Task>(i);
                if (task->Launch(entries[i].board,seconds,job.handle)) {
                    active.push_back(std::move(task));
                    peak=(std::max)(peak,active.size());
                    results[i].status="Running";
                } else {
                    ++tested;
                    results[i]={"Error","Could not launch worker"};
                    std::cerr << "Worker launch failed for " << entries[i].board.title << "\n";
                }
                changed=true;
            }
            if (changed) {
                Report(path,entries,results,seconds,true,workers,start);
                if (show) ShellExecuteW(nullptr,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
                show=false;
            }
            if (!active.empty()) Sleep(30);
        }
        Report(path,entries,results,seconds,false,workers,start);
        std::cerr << solved << "/" << total << " solved in "
                  << std::chrono::duration<double>(Clock::now()-start).count() << "s. Peak workers "
                  << peak << ". " << path << "\n";
        return stop ? 2 : 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
