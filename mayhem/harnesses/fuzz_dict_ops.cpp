// Fuzz the updatable (v4, format 403/402) dictionary: create it on memory as
// BinaryDictionary.createOnMemory does for the user-history / personal dictionaries, apply an
// input-driven sequence of the JNI mutation calls (words come from the user's typing), flush it
// with GC to a directory and re-open that directory with the v4 directory reader.
#include "fuzz_common.h"

#include <ftw.h>
#include <vector>

#include "dictionary/structure/dictionary_structure_with_buffer_policy_factory.h"
#include "dictionary/header/header_read_write_utils.h"
#include "dictionary/property/historical_info.h"
#include "dictionary/property/ngram_context.h"
#include "dictionary/property/ngram_property.h"
#include "dictionary/property/unigram_property.h"
#include "dictionary/property/word_property.h"
#include "suggest/core/dictionary/dictionary.h"

using namespace latinime;

namespace {
struct Reader {
    const uint8_t *d; size_t n; size_t p;
    bool empty() const { return p >= n; }
    int u8() { return p < n ? d[p++] : 0; }
    int u16() { int a = u8(); return a | (u8() << 8); }
    std::vector<int> word() {
        // length byte, then code points: 1 byte, or 2 bytes when the high bit is set
        int len = u8() % (MAX_WORD_LENGTH + 4);
        std::vector<int> w;
        for (int i = 0; i < len && !empty(); ++i) {
            int c = u8();
            if (c & 0x80) c = ((c & 0x7f) << 8) | u8();
            w.push_back(c);
        }
        return w;
    }
};

int rm_cb(const char *p, const struct stat *, int, struct FTW *) { return remove(p); }
void rm_rf(const std::string &p) { nftw(p.c_str(), rm_cb, 16, FTW_DEPTH | FTW_PHYS); }
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 1) return -1;
    Reader r{data, size, 0};
    const int formatVersion = (r.u8() & 1) ? 402 : 403;
    std::vector<int> locale;
    HeaderReadWriteUtils::insertCharactersIntoVector("en", &locale);
    DictionaryHeaderStructurePolicy::AttributeMap attrs;
    std::vector<int> k, v;
    HeaderReadWriteUtils::insertCharactersIntoVector("USES_FORGETTING_CURVE", &k);
    HeaderReadWriteUtils::insertCharactersIntoVector("1", &v);
    attrs[k] = v;
    auto policy = DictionaryStructureWithBufferPolicyFactory::newPolicyForOnMemoryDict(
            formatVersion, locale, &attrs);
    if (!policy) return 0;
    Dictionary dict(nullptr, std::move(policy));
    for (int op = 0; op < 256 && !r.empty(); ++op) {
        const int kind = r.u8() % 8;
        const int prob = r.u8();
        const int ts = r.u16();
        std::vector<int> w1 = r.word();
        // The Java callers (BinaryDictionary.addUnigramEntry/removeUnigramEntry/addNgramEntry/
        // updateEntriesForWordWithNgramContext) return early on an empty word, so the native
        // layer never sees one; skip such ops (kind 7 takes no word).
        if (w1.empty() && kind != 7) continue;
        switch (kind) {
            case 0: case 1: {
                UnigramProperty up(false, (prob & 1) != 0, (prob & 2) != 0, prob,
                        HistoricalInfo(ts, prob & 3, prob & 7));
                dict.addUnigramEntry(CodePointArrayView(w1), &up);
                break;
            }
            case 2: {
                std::vector<int> w2 = r.word();
                if (w2.empty()) break;
                NgramContext ctx(w1.data(), (int)w1.size(), (prob & 1) != 0);
                NgramProperty np(ctx, std::move(w2), prob, HistoricalInfo(ts, 0, 1));
                dict.addNgramEntry(&np);
                break;
            }
            case 3: {
                std::vector<int> w2 = r.word();
                if (w2.empty()) break;
                NgramContext ctx(w1.data(), (int)w1.size(), (prob & 1) != 0);
                dict.updateEntriesForWordWithNgramContext(&ctx, CodePointArrayView(w2),
                        (prob & 2) != 0, HistoricalInfo(ts, 0, 1));
                break;
            }
            case 4:
                dict.removeUnigramEntry(CodePointArrayView(w1));
                break;
            case 5: {
                std::vector<int> w2 = r.word();
                if (w2.empty()) break;
                NgramContext ctx(w1.data(), (int)w1.size(), false);
                dict.removeNgramEntry(&ctx, CodePointArrayView(w2));
                break;
            }
            case 6: {
                const WordProperty wp = dict.getWordProperty(CodePointArrayView(w1));
                (void)wp;
                dict.getProbability(CodePointArrayView(w1));
                break;
            }
            case 7: {
                int cps[MAX_WORD_LENGTH]; int cnt = 0; int tok = 0;
                for (int i = 0; i < 64; ++i) {
                    tok = dict.getNextWordAndNextToken(tok, cps, &cnt);
                    if (tok == 0) break;
                }
                break;
            }
        }
    }
    // Flush with GC to a fresh directory and read it back through the directory loader.
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !*tmp) tmp = "/tmp";
    std::string dir = std::string(tmp) + "/akdict-XXXXXX";
    if (!mkdtemp(&dir[0])) return 0;
    const std::string dictDir = dir + "/main";
    if (dict.flushWithGC(dictDir.c_str())) {
        auto reopened = DictionaryStructureWithBufferPolicyFactory::newPolicyForExistingDictFile(
                dictDir.c_str(), 0, 0, true /* isUpdatable */);
        if (reopened) {
            Dictionary d2(nullptr, std::move(reopened));
            int cps[MAX_WORD_LENGTH]; int cnt = 0; int tok = 0;
            for (int i = 0; i < 300; ++i) {
                cnt = 0;
                tok = d2.getNextWordAndNextToken(tok, cps, &cnt);
                if (cnt > 0 && cnt <= MAX_WORD_LENGTH) {
                    const WordProperty wp = d2.getWordProperty(CodePointArrayView(cps, cnt));
                    (void)wp;
                }
                if (tok == 0) break;
            }
        }
    }
    rm_rf(dir);
    return 0;
}
