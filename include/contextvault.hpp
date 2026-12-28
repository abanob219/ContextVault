#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace cv {
constexpr std::size_t max_document_bytes = 256 * 1024;
constexpr std::size_t max_store_bytes = 32 * 1024 * 1024;
struct Revision {
    std::uint64_t sequence{};
    std::string id, title, content, hash;
};
struct Evidence {
    std::string id, title, hash, text;
    std::uint64_t sequence{};
    std::size_t chunk{}, first_word{}, last_word{}, cost{};
    double relevance{}, score{};
    std::string citation() const;
};
struct Pack {
    std::vector<Evidence> evidence;
    std::size_t budget{}, used{};
    std::size_t indexed_chunks{}, candidate_chunks{};
    std::uint64_t as_of{};
    bool abstained{};
    std::string reason;
    std::string json() const;
};
class Store {
    std::vector<Revision> revisions_;
public:
    static Store load(const std::filesystem::path&);
    void save(const std::filesystem::path&) const;
    const std::vector<Revision>& revisions() const { return revisions_; }
    std::uint64_t ingest(std::string id, std::string title, std::string text);
    Pack compile(const std::string& query, std::size_t budget,
                 std::uint64_t as_of=0, bool baseline=false) const;
};
std::string hash_text(const std::string&);
std::string json_quote(const std::string&);
std::string read_bounded(const std::filesystem::path&, std::size_t limit);
std::string benchmark();
}
