#include <iostream>
#include <fstream>
#include <string>
#include <unordered_map>
#include <map>
#include <vector>
#include <algorithm>
#include <stdexcept>
#include <cctype>
#include <chrono>
#include <sstream>
#include <cstdlib>
#include <cstring>
#include <iomanip>

// ============================================================================
// Template: generic top-K extraction from any container of <string, int> pairs
// ============================================================================
template <typename MapType>
std::vector<std::pair<std::string, int>> getTopK(const MapType& freqMap, int k) {
    std::vector<std::pair<std::string, int>> entries(freqMap.begin(), freqMap.end());

    // Partial sort for efficiency: only sort top-k elements
    if (k > 0 && k < static_cast<int>(entries.size())) {
        std::partial_sort(entries.begin(), entries.begin() + k, entries.end(),
            [](const std::pair<std::string, int>& a, const std::pair<std::string, int>& b) {
                if (a.second != b.second) return a.second > b.second;
                return a.first < b.first;
            });
        entries.resize(k);
    } else {
        std::sort(entries.begin(), entries.end(),
            [](const std::pair<std::string, int>& a, const std::pair<std::string, int>& b) {
                if (a.second != b.second) return a.second > b.second;
                return a.first < b.first;
            });
    }
    return entries;
}

// ============================================================================
// VersionIndex: stores the word frequency map for a single version
// ============================================================================
class VersionIndex {
private:
    std::string versionId_;
    std::unordered_map<std::string, int> wordFreq_;

public:
    VersionIndex() = default;
    explicit VersionIndex(const std::string& versionId) : versionId_(versionId) {}

    const std::string& getVersionId() const { return versionId_; }
    const std::unordered_map<std::string, int>& getWordFreq() const { return wordFreq_; }

    void addWord(const std::string& word) {
        wordFreq_[word]++;
    }

    int getCount(const std::string& word) const {
        auto it = wordFreq_.find(word);
        if (it != wordFreq_.end()) return it->second;
        return 0;
    }

    // Operator overloading: merge another index into this one
    VersionIndex& operator+=(const VersionIndex& other) {
        for (const auto& pair : other.wordFreq_) {
            wordFreq_[pair.first] += pair.second;
        }
        return *this;
    }

    // Operator overloading: stream output
    friend std::ostream& operator<<(std::ostream& os, const VersionIndex& vi) {
        os << "VersionIndex[" << vi.versionId_ << "] with "
           << vi.wordFreq_.size() << " unique words";
        return os;
    }
};

// ============================================================================
// BufferReader: reads a file using a fixed-size buffer
// ============================================================================
class BufferReader {
private:
    std::string filePath_;
    size_t bufferSizeBytes_;
    char* buffer_;

public:
    BufferReader(const std::string& filePath, int bufferSizeKB)
        : filePath_(filePath), bufferSizeBytes_(static_cast<size_t>(bufferSizeKB) * 1024) {
        if (bufferSizeKB < 256 || bufferSizeKB > 1024) {
            throw std::invalid_argument("Buffer size must be between 256 and 1024 KB.");
        }
        buffer_ = new char[bufferSizeBytes_];
    }

    ~BufferReader() {
        delete[] buffer_;
    }

    // Prevent copying (owns raw pointer)
    BufferReader(const BufferReader&) = delete;
    BufferReader& operator=(const BufferReader&) = delete;

    /**
     * Reads the file in chunks of bufferSizeBytes_ and extracts words.
     * Words are continuous sequences of alphanumeric characters, lowercased.
     * Handles words that span buffer boundaries.
     */
    void buildIndex(VersionIndex& index) {
        std::ifstream file(filePath_, std::ios::binary);
        if (!file.is_open()) {
            throw std::runtime_error("Cannot open file: " + filePath_);
        }

        std::string carryOver; // holds partial word across buffer boundaries

        while (file) {
            file.read(buffer_, bufferSizeBytes_);
            std::streamsize bytesRead = file.gcount();
            if (bytesRead == 0) break;

            std::string currentWord = carryOver;
            carryOver.clear();

            for (std::streamsize i = 0; i < bytesRead; ++i) {
                char c = buffer_[i];
                if (std::isalnum(static_cast<unsigned char>(c))) {
                    currentWord += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                } else {
                    if (!currentWord.empty()) {
                        index.addWord(currentWord);
                        currentWord.clear();
                    }
                }
            }

            // If the buffer ends mid-word, carry it over
            if (!currentWord.empty()) {
                carryOver = currentWord;
            }
        }

        // Flush any remaining word
        if (!carryOver.empty()) {
            index.addWord(carryOver);
        }

        file.close();
    }
};

// ============================================================================
// VersionManager: manages multiple version indices
// ============================================================================
class VersionManager {
private:
    std::unordered_map<std::string, VersionIndex> versions_;

public:
    void addVersion(const std::string& versionId, VersionIndex&& index) {
        versions_[versionId] = std::move(index);
    }

    const VersionIndex& getVersion(const std::string& versionId) const {
        auto it = versions_.find(versionId);
        if (it == versions_.end()) {
            throw std::runtime_error("Version not found: " + versionId);
        }
        return it->second;
    }

    bool hasVersion(const std::string& versionId) const {
        return versions_.find(versionId) != versions_.end();
    }
};

// ============================================================================
// Abstract Query base class + derived query classes (Polymorphism)
// ============================================================================
class Query {
public:
    virtual ~Query() = default;
    virtual void execute(const VersionManager& vm) const = 0; // pure virtual
};

class WordCountQuery : public Query {
private:
    std::string versionId_;
    std::string word_;
    int bufferKB_;

public:
    WordCountQuery(const std::string& version, const std::string& word, int bufferKB)
        : versionId_(version), word_(word), bufferKB_(bufferKB) {}

    void execute(const VersionManager& vm) const override {
        const VersionIndex& idx = vm.getVersion(versionId_);
        // Lowercase the query word for case-insensitive lookup
        std::string lowerWord = word_;
        for (auto& c : lowerWord) c = std::tolower(static_cast<unsigned char>(c));

        int count = idx.getCount(lowerWord);
        std::cout << "Version: " << versionId_ << std::endl;
        std::cout << "Count: " << count << std::endl;
    }
};

class DiffQuery : public Query {
private:
    std::string version1_, version2_;
    std::string word_;
    int bufferKB_;

public:
    DiffQuery(const std::string& v1, const std::string& v2,
              const std::string& word, int bufferKB)
        : version1_(v1), version2_(v2), word_(word), bufferKB_(bufferKB) {}

    void execute(const VersionManager& vm) const override {
        const VersionIndex& idx1 = vm.getVersion(version1_);
        const VersionIndex& idx2 = vm.getVersion(version2_);

        std::string lowerWord = word_;
        for (auto& c : lowerWord) c = std::tolower(static_cast<unsigned char>(c));

        int count1 = idx1.getCount(lowerWord);
        int count2 = idx2.getCount(lowerWord);
        int diff = count2 - count1;

        std::cout << "Difference (" << version2_ << " - " << version1_ << "): " << diff << std::endl;
    }
};

class TopKQuery : public Query {
private:
    std::string versionId_;
    int k_;
    int bufferKB_;

public:
    TopKQuery(const std::string& version, int k, int bufferKB)
        : versionId_(version), k_(k), bufferKB_(bufferKB) {}

    void execute(const VersionManager& vm) const override {
        const VersionIndex& idx = vm.getVersion(versionId_);
        auto topK = getTopK(idx.getWordFreq(), k_);

        std::cout << "Top-" << k_ << " words in version " << versionId_ << ":" << std::endl;
        for (const auto& entry : topK) {
            std::cout << entry.first << " " << entry.second << std::endl;
        }
    }
};

// Bonus: Histogram query
class HistogramQuery : public Query {
private:
    std::string versionId_;
    int buckets_;
    int bufferKB_;

public:
    HistogramQuery(const std::string& version, int buckets, int bufferKB)
        : versionId_(version), buckets_(buckets), bufferKB_(bufferKB) {}

    void execute(const VersionManager& vm) const override {
        const VersionIndex& idx = vm.getVersion(versionId_);
        const auto& freq = idx.getWordFreq();

        if (freq.empty()) {
            std::cout << "No words indexed for version " << versionId_ << std::endl;
            return;
        }

        // Find min and max frequency
        int minF = freq.begin()->second, maxF = freq.begin()->second;
        for (const auto& p : freq) {
            if (p.second < minF) minF = p.second;
            if (p.second > maxF) maxF = p.second;
        }

        std::cout << "Frequency Histogram for version " << versionId_ << ":" << std::endl;

        if (minF == maxF) {
            std::cout << "[" << minF << " - " << maxF << "]: " << freq.size() << " words" << std::endl;
            return;
        }

        int range = maxF - minF + 1;
        int bucketSize = std::max(1, range / buckets_);
        std::vector<int> bucketCounts(buckets_, 0);

        for (const auto& p : freq) {
            int bi = (p.second - minF) / bucketSize;
            if (bi >= buckets_) bi = buckets_ - 1;
            bucketCounts[bi]++;
        }

        for (int i = 0; i < buckets_; ++i) {
            int lo = minF + i * bucketSize;
            int hi = (i == buckets_ - 1) ? maxF : lo + bucketSize - 1;
            std::cout << "[" << lo << " - " << hi << "]: " << bucketCounts[i] << " words" << std::endl;
        }
    }
};

// ============================================================================
// CLI Argument Parser
// ============================================================================
struct CLIArgs {
    std::string file;
    std::string file1, file2;
    std::string version, version1, version2;
    int buffer = 256;
    std::string query;
    std::string word;
    int top = 10;
    int buckets = 5; // for histogram bonus
};

CLIArgs parseArgs(int argc, char* argv[]) {
    CLIArgs args;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--file" && i + 1 < argc)        args.file = argv[++i];
        else if (arg == "--file1" && i + 1 < argc)   args.file1 = argv[++i];
        else if (arg == "--file2" && i + 1 < argc)   args.file2 = argv[++i];
        else if (arg == "--version" && i + 1 < argc)  args.version = argv[++i];
        else if (arg == "--version1" && i + 1 < argc) args.version1 = argv[++i];
        else if (arg == "--version2" && i + 1 < argc) args.version2 = argv[++i];
        else if (arg == "--buffer" && i + 1 < argc)   args.buffer = std::atoi(argv[++i]);
        else if (arg == "--query" && i + 1 < argc)    args.query = argv[++i];
        else if (arg == "--word" && i + 1 < argc)     args.word = argv[++i];
        else if (arg == "--top" && i + 1 < argc)      args.top = std::atoi(argv[++i]);
        else if (arg == "--buckets" && i + 1 < argc)  args.buckets = std::atoi(argv[++i]);
    }
    return args;
}

// ============================================================================
// Main
// ============================================================================
int main(int argc, char* argv[]) {
    try {
        auto startTime = std::chrono::high_resolution_clock::now();

        CLIArgs args = parseArgs(argc, argv);

        if (args.query.empty()) {
            throw std::invalid_argument("Missing --query argument. Use: word, diff, top, or histogram.");
        }

        VersionManager vm;

        if (args.query == "word" || args.query == "top" || args.query == "histogram") {
            // Single-file queries
            if (args.file.empty()) {
                throw std::invalid_argument("Missing --file argument.");
            }
            if (args.version.empty()) {
                throw std::invalid_argument("Missing --version argument.");
            }

            if (!vm.hasVersion(args.version)) {
                VersionIndex idx(args.version);
                BufferReader reader(args.file, args.buffer);
                reader.buildIndex(idx);
                vm.addVersion(args.version, std::move(idx));
            }

            if (args.query == "word") {
                if (args.word.empty()) {
                    throw std::invalid_argument("Missing --word argument for word query.");
                }
                WordCountQuery q(args.version, args.word, args.buffer);
                q.execute(vm);
            } else if (args.query == "top") {
                TopKQuery q(args.version, args.top, args.buffer);
                q.execute(vm);
            } else if (args.query == "histogram") {
                HistogramQuery q(args.version, args.buckets, args.buffer);
                q.execute(vm);
            }

        } else if (args.query == "diff") {
            if (args.file1.empty() || args.file2.empty()) {
                throw std::invalid_argument("Missing --file1 or --file2 for diff query.");
            }
            if (args.version1.empty() || args.version2.empty()) {
                throw std::invalid_argument("Missing --version1 or --version2 for diff query.");
            }
            if (args.word.empty()) {
                throw std::invalid_argument("Missing --word argument for diff query.");
            }

            {
                VersionIndex idx1(args.version1);
                BufferReader reader1(args.file1, args.buffer);
                reader1.buildIndex(idx1);
                vm.addVersion(args.version1, std::move(idx1));
            }
            {
                VersionIndex idx2(args.version2);
                BufferReader reader2(args.file2, args.buffer);
                reader2.buildIndex(idx2);
                vm.addVersion(args.version2, std::move(idx2));
            }

            DiffQuery q(args.version1, args.version2, args.word, args.buffer);
            q.execute(vm);

        } else {
            throw std::invalid_argument("Unknown query type: " + args.query +
                ". Supported: word, diff, top, histogram.");
        }

        auto endTime = std::chrono::high_resolution_clock::now();
        double elapsed = std::chrono::duration<double>(endTime - startTime).count();

        std::cout << "Buffer Size (KB): " << args.buffer << std::endl;
        std::cout << "Execution Time (s): " << elapsed << std::endl;

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
