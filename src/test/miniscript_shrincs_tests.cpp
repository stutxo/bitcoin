// Copyright (c) 2026-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <crypto/shrincs.h>
#include <script/interpreter.h>
#include <script/miniscript.h>
#include <script/script.h>
#include <serialize.h>
#include <util/strencodings.h>

#include <boost/test/unit_test.hpp>

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace {

using miniscript::EstimateShrincsWitness;
using miniscript::FromScript;
using miniscript::FromString;
using miniscript::ShrincsContext;
using miniscript::ShrincsSignatureInfo;
using Slot = std::optional<ShrincsSignatureInfo>;
constexpr ShrincsContext CTX{};
constexpr Slot F{ShrincsSignatureInfo{254}};
constexpr Slot L{ShrincsSignatureInfo{255}};
constexpr Slot EMPTY{};

template <typename T>
concept HasSatisfy = requires(const T& node, std::vector<std::vector<unsigned char>>& stack) {
    node.Satisfy(CTX, stack);
};
static_assert(!HasSatisfy<miniscript::Node<ShrincsContext::Key>>);

// Public fixtures from stutxo/shrincs-miniscript-review, vectors/leaves.json.
const std::string SINGLE{"2458f27d31e1753a063419328ea2fb99a038ea5c50622c08b3bed14c26a822e677dd4a10a0fd2b67344ee84ab1fa39a5"};
const std::string A{"b30696d7169bf7e76f0af6690d4b26940fd5083711bf0065810eb1ab7678ec6a62eebcbf54598cfeb656e650a4ef66f4"};
const std::string B{"fa222979a013bc4cb022c3b38e56d8aa1e6c56fdd9f6243216ea79fb04149d755ae06bcda655d3070ee3b542b86b0e5e"};
const std::string C{"7ecd92d92f983595d40ebfa00c7c98dee68e1db960fb06a5483e2cd3a965548f009fe95fce22e04132cc86375cff26ce"};
const std::string PK{"pk(shr(" + SINGLE + "))"};
const std::string MULTI{"multi_a(2,shr(" + A + "),shr(" + B + "),shr(" + C + "))"};

std::string Multi(size_t k, size_t n)
{
    std::string expr{"multi_a(" + std::to_string(k)};
    for (size_t i = 0; i < n; ++i) {
        ShrincsContext::Key key{};
        key.bytes[0] = i & 0xff;
        key.bytes[1] = i >> 8;
        expr += ",shr(" + HexStr(key.bytes) + ")";
    }
    return expr + ")";
}

} // namespace

BOOST_AUTO_TEST_SUITE(miniscript_shrincs_tests)

BOOST_AUTO_TEST_CASE(public_leaves)
{
    const auto check = [](const std::string& expr, const std::string& hex, const std::string& hash) {
        const auto node{FromString(expr, CTX)};
        BOOST_REQUIRE(node && node->IsSane());
        const CScript script{node->ToScript(CTX)};
        BOOST_CHECK_EQUAL(node->ScriptSize(), script.size());
        BOOST_CHECK_EQUAL(HexStr(script), hex);
        BOOST_CHECK_EQUAL(HexStr(ComputeTapleafHash(TAPROOT_LEAF_TAPSCRIPT, script)), hash);
        const auto decoded{FromScript(script, CTX)};
        BOOST_REQUIRE(decoded && decoded->IsSane());
        BOOST_CHECK(*decoded == *node);
        BOOST_CHECK(decoded->ToString(CTX) == expr);
        BOOST_CHECK(decoded->ToScript(CTX) == script);
    };
    check(PK, "30" + SINGLE + "d2", "a13766dac14f06e2db5f3d38f8c1676a198e19c855fb92be428e5b4a90c5cdba");
    check(MULTI, "30" + A + "d230" + B + "d430" + C + "d4529c", "a4023b312db37008ae617d3a19b02bf260e9d4e48815fce700bbb7317d443d05");
}

BOOST_AUTO_TEST_CASE(signature_choices)
{
    const auto pk{FromString(PK, CTX)};
    BOOST_REQUIRE(pk);
    BOOST_CHECK(pk->GetStackSize() == 1);
    BOOST_CHECK(pk->GetWitnessSize() == 5781);
    BOOST_CHECK(pk->GetMaxP2MRWitnessSize(0) == 5835);
    BOOST_CHECK(!pk->GetMaxP2MRWitnessSize(129));
    BOOST_CHECK(!EstimateShrincsWitness(*pk, std::array{EMPTY}, 0));
    BOOST_CHECK(!EstimateShrincsWitness(*pk, std::array{F, L}, 0));
    BOOST_CHECK(!EstimateShrincsWitness(*pk, std::array{F}, 129));
    const auto f{EstimateShrincsWitness(*pk, std::array{F}, 0)};
    const auto l{EstimateShrincsWitness(*pk, std::array{L}, 0)};
    BOOST_REQUIRE(f && l);
    BOOST_CHECK_EQUAL(f->witness_bytes, 605);
    BOOST_CHECK_EQUAL(l->witness_bytes, 5834);

    const auto multi{FromString(MULTI, CTX)};
    BOOST_REQUIRE(multi);
    BOOST_CHECK(multi->GetStackSize() == 3);
    BOOST_CHECK(multi->GetWitnessSize() == 11563);
    BOOST_CHECK(multi->GetMaxP2MRWitnessSize(0) == 11719);
    BOOST_CHECK(!EstimateShrincsWitness(*multi, std::array{F, L}, 0));
    BOOST_CHECK(!EstimateShrincsWitness(*multi, std::array{F, EMPTY, EMPTY}, 0));
    BOOST_CHECK(!EstimateShrincsWitness(*multi, std::array{F, L, F}, 0));
    const auto ff{EstimateShrincsWitness(*multi, std::array{F, EMPTY, F}, 0)};
    const auto fl{EstimateShrincsWitness(*multi, std::array{F, L, EMPTY}, 0)};
    const auto ll{EstimateShrincsWitness(*multi, std::array{EMPTY, L, L}, 0)};
    BOOST_REQUIRE(ff && fl && ll);
    BOOST_CHECK_EQUAL(ff->witness_bytes, 1259);
    BOOST_CHECK_EQUAL(fl->witness_bytes, 6488);
    BOOST_CHECK_EQUAL(ll->witness_bytes, 11717);
    BOOST_CHECK_EQUAL(ff->validation_weight, 150);
    BOOST_CHECK_EQUAL(fl->validation_weight, 825);
    BOOST_CHECK_EQUAL(ll->validation_weight, 1500);
    BOOST_CHECK_EQUAL(ff->stateful_signatures, 2);
    BOOST_CHECK_EQUAL(fl->stateful_signatures, 1);
    BOOST_CHECK_EQUAL(ll->stateful_signatures, 0);
}

BOOST_AUTO_TEST_CASE(composition)
{
    const auto both{FromString("and_v(v:" + PK + ",pk(shr(" + A + ")))", CTX)};
    BOOST_REQUIRE(both && both->IsSane());
    const CScript script{both->ToScript(CTX)};
    BOOST_CHECK_EQUAL(HexStr(script), "30" + SINGLE + "d330" + A + "d2");
    BOOST_CHECK(both->GetWitnessSize() == 2 * 5781);
    BOOST_CHECK(FromScript(script, CTX));
    BOOST_CHECK(!EstimateShrincsWitness(*both, std::array{F, L}, 0));
    const auto nonminimal{ParseHex("30" + SINGLE + "d26930" + A + "d2")};
    BOOST_CHECK(!FromScript(CScript(nonminimal.begin(), nonminimal.end()), CTX));

    const auto threshold{FromString("thresh(2," + PK + ",a:pk(shr(" + B + ")),a:pk(shr(" + C + ")))", CTX)};
    BOOST_REQUIRE(threshold && threshold->IsSane());
    BOOST_CHECK(threshold->GetWitnessSize() == 2 * 5781 + 1);
    BOOST_CHECK(FromScript(threshold->ToScript(CTX), CTX));
    const auto choice{FromString("or_i(" + PK + "," + MULTI + ")", CTX)};
    BOOST_REQUIRE(choice && choice->IsSane());
    BOOST_CHECK(choice->GetWitnessSize() == 11563 + 1);
    BOOST_CHECK(choice->GetStackSize() == 4);
}

BOOST_AUTO_TEST_CASE(reject_wrong_keys_and_opcodes)
{
    for (const auto& expr : std::vector<std::string>{
             "pk(" + A + ")", "pk(shr(" + A.substr(2) + "))", "pk(shr(" + A + "00))",
             "pk(shr(gg" + A.substr(2) + "))", "pkh(shr(" + A + "))", "pk_h(shr(" + A + "))",
             "multi(1,shr(" + A + "))", "multi_a(1,shr(" + A + ")," + B + ")",
             "multi_a(1,shr(" + A + "),)", "multi_a(1,shr(" + A + ")", "multi_a(2,shr(" + A + "))"}) {
        BOOST_CHECK_MESSAGE(!FromString(expr, CTX), expr);
    }
    const auto duplicate{FromString("multi_a(2,shr(" + A + "),shr(" + A + "))", CTX)};
    BOOST_REQUIRE(duplicate);
    BOOST_CHECK(!duplicate->IsSane());
    BOOST_CHECK(!EstimateShrincsWitness(*duplicate, std::array{F, L}, 0));
    for (const auto& hex : std::vector<std::string>{
             "20" + A.substr(0, 64) + "d2", "30" + A + "ac", "4c30" + A + "d2",
             "30" + A + "d230" + B + "ba529c", "30" + A + "ac30" + B + "d4529c"}) {
        const auto bytes{ParseHex(hex)};
        BOOST_CHECK_MESSAGE(!FromScript(CScript(bytes.begin(), bytes.end()), CTX), hex);
    }
}

BOOST_AUTO_TEST_CASE(serialization_boundaries)
{
    // Every indicator, with and without an explicit sighash byte.
    const auto pk{FromString(PK, CTX)};
    BOOST_REQUIRE(pk);
    const auto script{pk->ToScript(CTX)};
    for (unsigned i = 0; i < 256; ++i) {
        const auto indicator{static_cast<uint8_t>(i)};
        for (const bool explicit_type : {false, true}) {
            const Slot slot{ShrincsSignatureInfo{indicator, explicit_type}};
            const auto estimate{EstimateShrincsWitness(*pk, std::array{slot}, 0)};
            BOOST_REQUIRE(estimate);
            std::vector<unsigned char> sig(shrincs::SignatureSize(indicator) + explicit_type);
            sig.front() = indicator;
            if (explicit_type) sig.back() = SIGHASH_ALL;
            const CScriptWitness witness{{sig, {script.begin(), script.end()}, {0xc1}}};
            BOOST_CHECK_EQUAL(estimate->witness_bytes, GetSerializeSize(witness));
            BOOST_CHECK(estimate->witness_bytes <= pk->GetMaxP2MRWitnessSize(0).value());
        }
    }
}

BOOST_AUTO_TEST_CASE(compact_size_boundaries)
{
    // Exercise CompactSize transitions for script, control block and item count.
    for (const size_t n : {5, 6, 250, 251}) {
        const auto node{FromString(Multi(1, n), CTX)};
        BOOST_REQUIRE(node && node->IsSane());
        const CScript script{node->ToScript(CTX)};
        std::vector<Slot> slots(n);
        slots.front() = ShrincsSignatureInfo{255, true};
        for (const size_t depth : {0, 7, 8, 128}) {
            std::vector<std::vector<unsigned char>> stack(n);
            stack.back().resize(5778);
            stack.emplace_back(script.begin(), script.end());
            stack.emplace_back(1 + 32 * depth);
            const auto estimate{EstimateShrincsWitness(*node, slots, depth)};
            BOOST_REQUIRE(estimate);
            BOOST_CHECK_EQUAL(estimate->witness_bytes, GetSerializeSize(CScriptWitness{stack}));
            BOOST_CHECK(node->GetMaxP2MRWitnessSize(depth) == estimate->witness_bytes);
        }
    }
}

BOOST_AUTO_TEST_CASE(weight_bound)
{
    const auto fit{FromString(Multi(67, 67), CTX)};
    const auto shallow{FromString(Multi(68, 68), CTX)};
    const auto large{FromString(Multi(69, 69), CTX)};
    BOOST_REQUIRE(fit && shallow && large);
    BOOST_CHECK(fit->IsSane());
    BOOST_CHECK(!shallow->IsSane());
    BOOST_CHECK(!large->IsSane());
    constexpr auto budget{MAX_STANDARD_TX_WEIGHT - miniscript::internal::TX_BODY_LEEWAY_WEIGHT};
    BOOST_CHECK(shallow->GetMaxP2MRWitnessSize(0).value() <= budget);
    BOOST_CHECK(shallow->GetMaxP2MRWitnessSize(128).value() > budget);
    BOOST_CHECK(large->GetMaxP2MRWitnessSize(0).value() > budget);
    // A concrete choice can be small even when the all-stateless bound fails.
    const auto estimate{EstimateShrincsWitness(*large, std::vector<Slot>(69, F), 128)};
    BOOST_REQUIRE(estimate);
    BOOST_CHECK(estimate->witness_bytes <= budget);
}

BOOST_AUTO_TEST_SUITE_END()
