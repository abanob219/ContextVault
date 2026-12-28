#include "contextvault.hpp"
#include <sstream>
#include <set>
#include <vector>

namespace cv {
namespace {
struct Trial { std::string query; std::set<std::string> relevant; };
struct Summary { int matched=0, expected=0, selected=0, redundant=0, used=0; };
void accumulate(Summary& s,const Pack& p,const std::set<std::string>& truth) {
    std::set<std::string> found;
    std::set<std::string> hashes;
    for(const auto& e:p.evidence) {
        if(truth.contains(e.id)) found.insert(e.id);
        ++s.selected;
        if(!hashes.insert(e.hash).second) ++s.redundant;
    }
    s.matched+=found.size();s.expected+=truth.size();s.used+=p.used;
}
std::string serialize(const Summary& s) {
    std::ostringstream o;
    o<<"{\"unique_gold_documents\":"<<s.matched<<",\"total_gold_documents\":"<<s.expected
     <<",\"gold_recall\":"<<double(s.matched)/s.expected<<",\"selected_chunks\":"<<s.selected
     <<",\"exact_duplicate_chunks\":"<<s.redundant<<",\"budget_units_used\":"<<s.used<<'}';
    return o.str();
}
}
std::string benchmark() {
    Store s;
    std::vector<Trial> trials;
    struct Scenario { const char* topic; const char* first; const char* second; const char* third; };
    const Scenario cases[]={
        {"cooling","coolant circulation requires inlet pressure sensor threshold eight bars before startup","reserve fan activation occurs after temperature exceeds sixty degrees during operation","maintenance inspection checks dust accumulation and filter integrity each month"},
        {"battery","battery reserve energy must remain above thirty percent before field deployment","battery packs require thermal monitoring and calibration near charging stations","battery replacement schedule follows cycle counts and measured internal resistance"},
        {"routing","routing packets follows destination prefix selection and deterministic tie ordering","routing gateway health checks run every minute with timeout retry settings","routing cache expiration prevents stale map entries following network topology changes"},
        {"irrigation","irrigation requires moisture sensor calibration before valve opening during dry periods","irrigation schedule considers rainfall forecast and root depth during summer","irrigation pressure regulator protects pipes during peak water demand"},
        {"archive","archive retention policy applies to immutable monthly event snapshots","archive restoration verifies checksum and validates schema compatibility prior to import","archive replication uses geographically separate copies and periodic integrity audits"}
    };
    for(const auto& c:cases) {
        const std::string base=c.topic;
        // Give exact duplicate documents stronger lexical frequency to stress the baseline.
        std::string canonical=base+" "+base+" "+base+" "+base+" "+c.first;
        s.ingest(base+"_guide","Guide "+base,canonical);
        for(int j=0;j<4;++j) s.ingest(base+"_mirror"+std::to_string(j),"Guide "+base,canonical);
        s.ingest(base+"_procedure","Procedure "+base,c.second);
        s.ingest(base+"_policy","Policy "+base,c.third);
        trials.push_back({base,{base+"_guide",base+"_procedure",base+"_policy"}});
    }
    s.ingest("unrelated","Cooking","Fresh apples and flour make a tasty pie with cinnamon.");
    Summary proposed,naive;
    constexpr std::size_t budget=100;
    std::ostringstream details;
    bool first=true;
    for(const auto& t:trials) {
        auto a=s.compile(t.query,budget,0,false),b=s.compile(t.query,budget,0,true);
        // Mirror copies contain the same fact as guide. Map them to guide before independent label scoring.
        for(auto* p:{&a,&b}) for(auto& e:p->evidence)
            if(e.id.starts_with(t.query+"_mirror")) e.id=t.query+"_guide";
        accumulate(proposed,a,t.relevant);accumulate(naive,b,t.relevant);
        if(!first)details<<',';
        first=false;
        details<<"{\"query\":"<<json_quote(t.query)<<",\"proposed_ids\":[";
        for(std::size_t i=0;i<a.evidence.size();++i) details<<(i?",":"")<<json_quote(a.evidence[i].id);
        details<<"],\"baseline_ids\":[";
        for(std::size_t i=0;i<b.evidence.size();++i) details<<(i?",":"")<<json_quote(b.evidence[i].id);
        details<<"]}";
    }
    std::ostringstream result;
    result<<"{\"fixture\":\"synthetic duplicate-heavy five-topic benchmark\",\"queries\":"<<trials.size()
          <<",\"budget_per_query\":"<<budget<<",\"proposed\":"<<serialize(proposed)
          <<",\"baseline\":"<<serialize(naive)<<",\"details\":["<<details.str()<<"]}";
    return result.str();
}
}
