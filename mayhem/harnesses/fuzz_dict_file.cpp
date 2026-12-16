// Fuzz the binary dictionary file reader (v202 single-file .dict, as BinaryDictionary.open does
// for a dictionary the user imports): open via the factory, wrap in latinime::Dictionary and run
// the read-side queries the app runs (word iteration, word properties, probabilities, header).
#include "fuzz_common.h"

#include <vector>

#include "dictionary/structure/dictionary_structure_with_buffer_policy_factory.h"
#include "dictionary/property/ngram_context.h"
#include "dictionary/property/word_property.h"
#include "suggest/core/dictionary/dictionary.h"

using namespace latinime;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    std::string path = fuzz_write_temp(data, size, ".dict");
    if (path.empty()) return 0;
    {
        auto policy = DictionaryStructureWithBufferPolicyFactory::newPolicyForExistingDictFile(
                path.c_str(), 0, (int)size, false /* isUpdatable */);
        if (policy) {
            Dictionary dict(nullptr, std::move(policy));
            int codePoints[MAX_WORD_LENGTH];
            int count = 0;
            int token = 0;
            std::vector<std::vector<int>> words;
            for (int i = 0; i < 2000; ++i) {
                count = 0;
                token = dict.getNextWordAndNextToken(token, codePoints, &count);
                if (count > 0 && count <= MAX_WORD_LENGTH && words.size() < 64) {
                    words.emplace_back(codePoints, codePoints + count);
                }
                if (token == 0) break;
            }
            for (size_t i = 0; i < words.size(); ++i) {
                const CodePointArrayView view(words[i]);
                dict.getProbability(view);
                dict.getMaxProbabilityOfExactMatches(view);
                const WordProperty wp = dict.getWordProperty(view);
                (void)wp;
                if (i > 0) {
                    NgramContext ctx(words[i - 1].data(), (int)words[i - 1].size(), false);
                    dict.getNgramProbability(&ctx, view);
                }
            }
        }
    }
    unlink(path.c_str());
    return 0;
}
