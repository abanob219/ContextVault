#include "contextvault.hpp"
#include <iostream>
#include <charconv>
#include <stdexcept>
#include <string>

namespace {
void usage() {
    std::cerr << "ContextVault\n"
        " contextvault init STORE\n"
        " contextvault ingest STORE ID TITLE FILE\n"
        " contextvault list STORE\n"
        " contextvault verify STORE\n"
        " contextvault read STORE REVISION\n"
        " contextvault compile STORE QUERY WORD_BUDGET [--as-of REVISION] [--baseline]\n"
        " contextvault benchmark\n";
}
std::uint64_t number(const std::string& value) {
    std::uint64_t n{};
    const auto r=std::from_chars(value.data(),value.data()+value.size(),n);
    if(r.ec!=std::errc{} || r.ptr!=value.data()+value.size()) throw std::runtime_error("invalid integer: "+value);
    return n;
}
}
int main(int argc,char** argv) {
    try {
        if(argc<2) {usage();return 2;}
        std::string cmd=argv[1];
        if(cmd=="benchmark" && argc==2) {std::cout<<cv::benchmark()<<'\n';return 0;}
        if(argc<3) {usage();return 2;}
        std::filesystem::path path=argv[2];
        if(cmd=="init" && argc==3) {
            if(std::filesystem::exists(path)) throw std::runtime_error("store already exists");
            cv::Store{}.save(path);std::cout<<"{\"initialized\":true}\n";return 0;
        }
        auto store=cv::Store::load(path);
        if(cmd=="ingest" && argc==6) {
            auto before=store.revisions().size();
            auto seq=store.ingest(argv[3],argv[4],cv::read_bounded(argv[5],cv::max_document_bytes));
            bool changed=store.revisions().size()!=before;
            if(changed)store.save(path);
            std::cout<<"{\"revision\":"<<seq<<",\"changed\":"<<(changed?"true":"false")<<"}\n";
        } else if(cmd=="list" && argc==3) {
            std::cout<<'[';bool first=true;
            for(const auto& r:store.revisions()) {
                if(!first)std::cout<<',';
                first=false;
                std::cout<<"{\"id\":"<<cv::json_quote(r.id)<<",\"title\":"<<cv::json_quote(r.title)
                  <<",\"revision\":"<<r.sequence<<",\"hash\":"<<cv::json_quote(r.hash)
                  <<",\"bytes\":"<<r.content.size()<<'}';
            }
            std::cout<<"]\n";
        } else if(cmd=="verify" && argc==3) {
            std::cout<<"{\"valid\":true,\"revisions\":"<<store.revisions().size()<<"}\n";
        } else if(cmd=="read" && argc==4) {
            auto seq=number(argv[3]);
            if(!seq||seq>store.revisions().size())throw std::runtime_error("unknown revision");
            const auto& r=store.revisions()[seq-1];
            std::cout<<"{\"id\":"<<cv::json_quote(r.id)<<",\"revision\":"<<seq<<",\"hash\":"<<cv::json_quote(r.hash)
              <<",\"title\":"<<cv::json_quote(r.title)<<",\"content\":"<<cv::json_quote(r.content)<<"}\n";
        } else if(cmd=="compile" && argc>=5) {
            bool baseline=false;std::uint64_t asof=0;
            for(int i=5;i<argc;++i) {
                std::string arg=argv[i];
                if(arg=="--baseline"&&!baseline)baseline=true;
                else if(arg=="--as-of"&&!asof&&i+1<argc) {asof=number(argv[++i]);if(!asof) throw std::runtime_error("revision starts at 1");}
                else throw std::runtime_error("invalid compile option");
            }
            std::cout<<store.compile(argv[3],number(argv[4]),asof,baseline).json()<<'\n';
        } else {usage();return 2;}
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"contextvault: "<<e.what()<<'\n';return 1;
    }
}
