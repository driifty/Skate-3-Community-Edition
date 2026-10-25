#include "skate3/render/query_debug.hpp"
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace skate3;using namespace skate3::render;
unsigned checks=0;
void require(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
template<class F>void rejects(F action,const char* why){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}require(rejected,why);}
std::uint32_t u(float value){return std::bit_cast<std::uint32_t>(value);}
void write(const std::filesystem::path& path,const std::vector<std::uint8_t>& data){std::ofstream f(path,std::ios::binary|std::ios::trunc);if(!f.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size())))throw std::runtime_error("Cannot write fixture");}
struct Temporary {
    std::filesystem::path folder=std::filesystem::temp_directory_path()/("skate3-query-viz-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temporary(){if(!std::filesystem::create_directory(folder))throw std::runtime_error("Temp collision");}
    ~Temporary(){std::error_code ec;std::filesystem::remove(folder/"query.bin",ec);std::filesystem::remove(folder,ec);}
};
}
int main(int argc,char** argv){try{
    QueryDebugCase c;c.count=1;
    c.words={u(0),u(0),u(0),u(0),u(0),u(4),u(4),u(0),u(0),0x03202020,
             u(1),u(2),u(1),u(.5f),0,0,0,u(5),u(10),u(1),0,0,0,0};
    std::vector<std::uint8_t> bytes={'S','K','3','W','Q','R','0','1',1,0,0,0};
    for(auto w:c.words)for(unsigned j=0;j<4;++j)bytes.push_back(static_cast<std::uint8_t>(w>>(24-8*j)));
    Temporary temp;const auto path=temp.folder/"query.bin";write(path,bytes);
    const auto loaded=read_query_debug_case(path,0);require(loaded.words==c.words&&loaded.count==1,"Raw corpus words remain unchanged");
    rejects([&]{read_query_debug_case(path,1);},"Out of range rejected");
    const auto view=evaluate_query_debug_case(loaded);
    require(view.candidate.result.native_return==1&&view.rust.result.native_return==1,"Existing native query paths evaluate under both policies");
    require(query_debug_focus(view).x==1 && query_debug_focus(view).y==2,"Focus is caller sphere centre, not snapped geometry");
    require(describe_query_debug(view).find("SYNTHETIC")!=std::string::npos,"Origin warning visible in diagnostics");
    std::vector<LineVertex> lines;append_query_debug_lines(lines,view);
    require(!lines.empty()&&lines.size()%2==0,"Debug geometry is paired line-list vertices");
    for(const auto& vertex:lines)for(float x:vertex.position)require(std::isfinite(x),"Only finite presentation vertices");
    std::vector<LineVertex> only;append_query_debug_lines(only,view,false,false);
    require(only.size()<lines.size(),"Policy overlays independently disabled without changing inputs");
    require(view.input.words==c.words,"Presentation cannot mutate query inputs");
    for(auto size:{std::size_t(0),std::size_t(8),bytes.size()-1}){write(path,{bytes.begin(),bytes.begin()+size});rejects([&]{read_query_debug_case(path,0);},"Truncated corpus rejected");}
    auto bad=bytes;bad.push_back(0);write(path,bad);rejects([&]{read_query_debug_case(path,0);},"Trailing corpus rejected");
    bad=bytes;bad[8]=0;write(path,bad);rejects([&]{read_query_debug_case(path,0);},"Empty corpus rejected");
    bad=bytes;bad[8]=1;bad[10]=2;write(path,bad);rejects([&]{read_query_debug_case(path,0);},"Oversized corpus rejected");
    bad=bytes;bad[12+23*4+3]=1;write(path,bad);rejects([&]{read_query_debug_case(path,0);},"Unsupported reserved words rejected");
    if(argc>1&&std::filesystem::exists(argv[1])){
        const auto replay=evaluate_query_debug_case(read_query_debug_case(argv[1],4169));
        std::cout<<describe_query_debug(replay);
        std::cout<<diagnose_query_debug_arithmetic(replay.input);
        require(replay.candidate.result.native_return!=0&&replay.rust.result.native_return==0,"Original reported accept flip reproduced without policy changes");
        require(std::bit_cast<float>(replay.candidate.refinement_chosen[0])<std::bit_cast<float>(replay.candidate.result.trace.separation),
                "Default refinement rejects the lower projected separation rather than changing the comparison");
        require(replay.rust.refinement_chosen[0]==replay.rust.result.trace.separation && replay.rust.result.trace.refined,
                "Rust-policy equality passes the existing greater-equal refinement gate");
    }else std::cout<<"SKIP private University accept-flip case (corpus not present)\n";
    std::cout<<"PASS "<<checks<<" query-debug checks (read-only synthetic replay, no Xbox parity claim)\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
