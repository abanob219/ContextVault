#include "contextvault.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace cv {
namespace {
bool ascii_alnum(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
char lower(unsigned char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : char(c); }
const std::unordered_set<std::string> stop = {
    "a","an","and","the","of","or","to","in","is","are","for","as","it","by",
    "what","how","when","where","which","why","can","do","does","with","from","on","at",
    "was","were","be","this","that","i","you","your","my","please","tell","about"
};
struct Word { std::string term; std::size_t begin,end; };
std::vector<Word> words(const std::string& s) {
    std::vector<Word> out;
    for (std::size_t i=0;i<s.size();) {
        if (!ascii_alnum(s[i])) { ++i; continue; }
        auto start=i;
        std::string token;
        while(i<s.size() && ascii_alnum(s[i])) {
            token += lower(s[i]); ++i;
        }
        out.push_back({std::move(token),start,i});
    }
    return out;
}
std::set<std::string> terms(const std::string& s) {
    std::set<std::string> result;
    for (const auto& w: words(s)) if (!stop.contains(w.term)) result.insert(w.term);
    return result;
}
double similarity(const std::set<std::string>& a,const std::set<std::string>& b) {
    std::size_t n=0;
    auto i=a.begin(),j=b.begin();
    while(i!=a.end() && j!=b.end()) {
        if(*i==*j) {++n;++i;++j;}
        else if(*i<*j) ++i; else ++j;
    }
    return a.empty() && b.empty()? 1.0 : double(n)/(a.size()+b.size()-n);
}
void put64(std::ostream& out,std::uint64_t v) {
    for(int i=0;i<8;++i) { out.put(char(v&255)); v >>=8; }
}
std::uint64_t get64(std::istream& in) {
    std::uint64_t v=0;
    for(int i=0;i<8;++i) {
        int c=in.get(); if(c<0) throw std::runtime_error("truncated store");
        v |= std::uint64_t(c)<<(8*i);
    }
    return v;
}
void putstr(std::ostream& out,const std::string& s) { put64(out,s.size()); out.write(s.data(),s.size()); }
std::string getstr(std::istream& in,std::size_t limit) {
    auto size=get64(in);
    if(size>limit) throw std::runtime_error("invalid field size in store");
    std::string s(size,'\0');
    if(!in.read(s.data(),size)) throw std::runtime_error("truncated store field");
    return s;
}
bool utf8(const std::string& s) {
    for(std::size_t i=0;i<s.size();) {
        unsigned char c=s[i++];
        if(c<0x80) continue;
        int n; std::uint32_t val, min;
        if(c>=0xc2 && c<=0xdf){n=1;val=c&31;min=0x80;}
        else if(c>=0xe0 && c<=0xef){n=2;val=c&15;min=0x800;}
        else if(c>=0xf0 && c<=0xf4){n=3;val=c&7;min=0x10000;}
        else return false;
        if(i+n>s.size())return false;
        while(n--) {
            unsigned char x=s[i++];
            if((x&0xc0)!=0x80)return false;
            val=(val<<6)|(x&63);
        }
        if(val<min||val>0x10ffff||(val>=0xd800&&val<=0xdfff))return false;
    }
    return true;
}
void validate(const std::string& id,const std::string& title,const std::string& content) {
    if(id.empty() || id.size()>64 || !std::all_of(id.begin(),id.end(),[](unsigned char c){
        return ascii_alnum(c)||c=='-'||c=='_';})) throw std::runtime_error("id must be 1..64 ASCII letters/digits/hyphen/underscore");
    if(title.empty() || title.size()>256 || content.empty() || content.size()>max_document_bytes ||
       content.find('\0')!=std::string::npos || title.find('\0')!=std::string::npos ||
       !utf8(content) || !utf8(title) || words(content).empty())
        throw std::runtime_error("invalid title or content size/format");
}
struct Indexed {
    Evidence evidence;
    std::map<std::string,int> tf;
    std::set<std::string> unique;
    std::size_t length{};
};
}
std::string hash_text(const std::string& s) {
    std::uint64_t h=14695981039346656037ULL;
    for(unsigned char c:s) {h^=c; h*=1099511628211ULL;}
    std::ostringstream o; o<<std::hex<<std::setw(16)<<std::setfill('0')<<h; return o.str();
}
std::string json_quote(const std::string& s) {
    std::ostringstream o; o<<'"';
    for(unsigned char c:s) {
        if(c=='"'||c=='\\') o<<'\\'<<char(c);
        else if(c=='\n') o<<"\\n";
        else if(c=='\r') o<<"\\r";
        else if(c=='\t') o<<"\\t";
        else if(c<32) o<<"\\u00"<<std::hex<<std::setw(2)<<std::setfill('0')<<int(c)<<std::dec;
        else o<<char(c);
    }
    o<<'"'; return o.str();
}
std::string read_bounded(const std::filesystem::path& file,std::size_t limit) {
    std::ifstream in(file,std::ios::binary);
    if(!in) throw std::runtime_error("cannot open "+file.string());
    std::string s; char buffer[4096];
    while(in) {
        in.read(buffer,sizeof buffer);
        auto n=static_cast<std::size_t>(in.gcount());
        if(n>limit-s.size()) throw std::runtime_error("input exceeds size limit");
        s.append(buffer,n);
    }
    if(!in.eof()) throw std::runtime_error("input read failed");
    return s;
}
std::uint64_t Store::ingest(std::string id,std::string title,std::string content) {
    validate(id,title,content);
    for(auto i=revisions_.rbegin();i!=revisions_.rend();++i) {
        if(i->id==id) {
            if(i->title==title && i->content==content) return i->sequence;
            break;
        }
    }
    if(revisions_.size()>=10000) throw std::runtime_error("revision limit");
    auto h=hash_text(content);
    revisions_.push_back({revisions_.size()+1,std::move(id),std::move(title),std::move(content),std::move(h)});
    return revisions_.back().sequence;
}
void Store::save(const std::filesystem::path& p) const {
    std::ostringstream payload(std::ios::binary);
    put64(payload,revisions_.size());
    for(const auto& r:revisions_) {
        put64(payload,r.sequence); putstr(payload,r.id);putstr(payload,r.title);putstr(payload,r.content);putstr(payload,r.hash);
    }
    auto s=payload.str();
    if(s.size()>max_store_bytes-24) throw std::runtime_error("store size limit");
    auto tmp=p; tmp+=".tmp";
    {
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        if(!out) throw std::runtime_error("cannot create store temporary file");
        out<<"CVLT0001"<<hash_text(s);out.write(s.data(),s.size());
        out.flush();
        if(!out) throw std::runtime_error("store write failed");
    }
    std::filesystem::rename(tmp,p);
}
Store Store::load(const std::filesystem::path& p) {
    auto bytes=read_bounded(p,max_store_bytes);
    if(bytes.size()<24 || bytes.substr(0,8)!="CVLT0001" || hash_text(bytes.substr(24))!=bytes.substr(8,16))
        throw std::runtime_error("invalid store format/checksum");
    std::istringstream in(bytes.substr(24),std::ios::binary);
    auto count=get64(in);
    if(count>10000) throw std::runtime_error("revision limit");
    Store store;
    for(std::uint64_t i=1;i<=count;++i) {
        auto seq=get64(in);auto id=getstr(in,64);auto title=getstr(in,256);
        auto content=getstr(in,max_document_bytes);auto hash=getstr(in,16);
        validate(id,title,content);
        if(seq!=i || hash!=hash_text(content)) throw std::runtime_error("revision integrity failure");
        store.revisions_.push_back({seq,std::move(id),std::move(title),std::move(content),std::move(hash)});
    }
    if(in.peek()!=std::char_traits<char>::eof()) throw std::runtime_error("unexpected trailing data");
    return store;
}
std::string Evidence::citation() const {
    return id+"@"+std::to_string(sequence)+":"+hash+"#"+std::to_string(chunk)+
        ":words"+std::to_string(first_word)+"-"+std::to_string(last_word);
}
std::string Pack::json() const {
    std::ostringstream o;
    o<<std::setprecision(8)<<"{\"as_of\":"<<as_of<<",\"budget\":"<<budget<<",\"used\":"<<used
    <<",\"indexed_chunks\":"<<indexed_chunks<<",\"candidate_chunks\":"<<candidate_chunks
    <<",\"abstained\":"<<(abstained?"true":"false")<<",\"reason\":"<<json_quote(reason)<<",\"evidence\":[";
    bool first=true;
    for(const auto& e:evidence) {
        if(!first) o<<',';
        first=false;
        o<<"{\"id\":"<<json_quote(e.id)<<",\"title\":"<<json_quote(e.title)
        <<",\"revision\":"<<e.sequence<<",\"hash\":"<<json_quote(e.hash)<<",\"citation\":"<<json_quote(e.citation())
        <<",\"first_word\":"<<e.first_word<<",\"last_word\":"<<e.last_word
        <<",\"chunk\":"<<e.chunk<<",\"cost\":"<<e.cost<<",\"relevance\":"<<e.relevance
        <<",\"score\":"<<e.score<<",\"text\":"<<json_quote(e.text)<<'}';
    }
    o<<"]}";return o.str();
}
Pack Store::compile(const std::string& query,std::size_t budget,std::uint64_t as_of,bool baseline) const {
    if(query.size()>4096 || budget>100000) throw std::runtime_error("query or budget exceeds limit");
    Pack pack;
    pack.budget=budget;
    if(!as_of) as_of=revisions_.size();
    if(as_of>revisions_.size()) throw std::runtime_error("as-of revision exceeds latest");
    pack.as_of=as_of;
    auto qt=terms(query);
    if(qt.empty()) {pack.abstained=true;pack.reason="no searchable query terms";return pack;}
    std::map<std::string,const Revision*> snapshot;
    for(const auto& r:revisions_) if(r.sequence<=as_of) snapshot[r.id]=&r;
    std::vector<Indexed> docs;
    std::unordered_map<std::string,std::vector<std::size_t>> inverted;
    double avg=0;
    for(const auto& [id,r]:snapshot) {
        const auto w=words(r->content);
        for(std::size_t b=0,chunk=0;b<w.size();b+=75,++chunk) {
            const auto end=std::min(b+90,w.size());
            Indexed idx;
            idx.evidence={r->id,r->title,r->hash,r->content.substr(w[b].begin,w[end-1].end-w[b].begin),r->sequence,chunk,b+1,end,0,0,0};
            // Budget unit is ASCII word count + citation/title overhead, not model BPE tokens.
            idx.evidence.cost=end-b+words(idx.evidence.citation()).size()+words(r->title).size()+3;
            for(auto j=b;j<end;++j) if(!stop.contains(w[j].term)) {
                ++idx.tf[w[j].term];idx.unique.insert(w[j].term);
            }
            idx.length=end-b;avg+=idx.length;
            for(const auto& [t,_]:idx.tf) inverted[t].push_back(docs.size());
            docs.push_back(std::move(idx));
            if(end==w.size()) break;
        }
    }
    pack.indexed_chunks=docs.size();
    if(docs.empty()) {pack.abstained=true;pack.reason="empty snapshot";return pack;}
    avg/=docs.size();
    std::map<std::size_t,std::pair<double,std::size_t>> ranked;
    constexpr double k1=1.2,b=0.75;
    for(const auto& t:qt) {
        const auto found=inverted.find(t); if(found==inverted.end()) continue;
        const auto& posting=found->second;
        double idf=std::log(1+(docs.size()-posting.size()+0.5)/(posting.size()+0.5));
        for(auto i:posting) {
            auto& d=docs[i];double tf=d.tf.at(t);
            auto& [score,matches]=ranked[i];
            score+=idf*tf*(k1+1)/(tf+k1*(1-b+b*d.length/avg));
            ++matches;
        }
    }
    std::vector<std::size_t> candidates;
    double maximum=0;
    for(const auto& [i,p]:ranked) {
        // Queries with multiple terms require at least 40% lexical coverage.
        if(p.second*5<qt.size()*2) continue;
        docs[i].evidence.relevance=p.first;
        maximum=std::max(maximum,p.first);
        candidates.push_back(i);
    }
    pack.candidate_chunks=candidates.size();
    std::vector<std::size_t> selected;
    std::unordered_map<std::string,std::size_t> per_doc;
    while(true) {
        std::size_t best=docs.size(); double best_score=-1;
        for(auto i:candidates) {
            const auto& d=docs[i];
            if(std::find(selected.begin(),selected.end(),i)!=selected.end() ||
                d.evidence.cost>budget-pack.used) continue;
            double novelty=0;
            for(auto j:selected) novelty=std::max(novelty,similarity(d.unique,docs[j].unique));
            if(!baseline && novelty>=0.72) continue;
            double relevance=d.evidence.relevance/maximum;
            double fresh=double(d.evidence.sequence)/as_of;
            double score=baseline? relevance : 0.72*relevance+0.12*fresh+0.16*(1-novelty)-0.08*per_doc[d.evidence.id];
            if(score>best_score) {best=i;best_score=score;}
        }
        if(best==docs.size()) break;
        selected.push_back(best);
        auto e=docs[best].evidence; e.score=best_score;
        ++per_doc[e.id];pack.used+=e.cost;pack.evidence.push_back(std::move(e));
    }
    pack.abstained=pack.evidence.empty();
    if(pack.abstained) pack.reason=candidates.empty()?"insufficient lexical coverage":"no relevant evidence fits budget";
    else pack.reason="retrieved evidence only; correctness requires source inspection";
    return pack;
}
}
