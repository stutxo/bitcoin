# Experimental SHRINCS Miniscript for P2MR

This is a public-key compiler and size model for the Hashcover draft. It assumes
P2MR and CHECKSHRINCS rules are active and the leaf version is `0xc0`. Use test
data only. The fork's interpreter, consensus rules and wallet are unchanged.

## One key gives one vote

In `miniscript::ShrincsContext`, `shr(…)` contains the 96 hex digits of a
48-byte public key. The same key supports a stateful FXMSS signature (F) or
a stateless fallback (L). Either mode satisfies one check. A script cannot
infer how many unused stateful signatures the signer has left.

| Expression in this context | Script | Bytes |
| --- | --- | ---: |
| `pk(shr(A))` | `<A> CHECKSHRINCS` | 50 |
| `and_v(v:pk(shr(A)),pk(shr(B)))` | `<A> CHECKSHRINCSVERIFY <B> CHECKSHRINCS` | 100 |
| `multi_a(2,shr(A),shr(B),shr(C))` | `<A> CHECKSHRINCS <B> CHECKSHRINCSADD <C> CHECKSHRINCSADD 2 NUMEQUAL` | 152 |

Substitute public key hex for A, B and C. Each key push takes 49 bytes.
The context rejects bare keys, key hashes, ordinary `multi` and mixed check
families. Check `IsSane()` after parsing. It rejects repeated key bytes, but
independence of distinct owners is an external policy assumption. A mode
restriction would need an explicit script guard. This prototype has no
mode-specific key types.

## Measuring a spend

Call `miniscript::FromString(expression, ctx)` or `miniscript::FromScript(script, ctx)`.
Both return an optional node. For a parsed node, `ToScript(ctx)` emits the script
and `ToString(ctx)` returns the expression with lowercase keys.

* `GetWitnessSize()` bounds serialized satisfaction arguments, including each item's length.
* `GetMaxP2MRWitnessSize(depth)` also includes the item count, script and control
  block. This bound can be conservative when different branches maximize bytes
  and item count. `IsSane()` budgets for depth 128, a one-input, one-output
  transaction with 378 weight units outside the witness, and a possible
  non-default sighash byte on each signature. Check the actual transaction
  separately for fees, weight and relay policy.
* `EstimateShrincsWitness` accepts just `pk` or `multi_a` and one optional
  `ShrincsSignatureInfo` per key in script order. Use `std::nullopt` for an
  empty argument. Supply the indicator byte and whether a sighash byte will
  be appended. A concrete estimate can fit even when the worst case fails.
  Both P2MR calculations exclude an annex.

At depth zero with default sighash, F below uses indicator 254 (548 bytes)
and L uses 255 (5,777 bytes). Other F indicators have different sizes.

| Leaf | Choices in key order | Witness bytes | Validation weight spent | Stateful signatures |
| --- | --- | ---: | ---: | ---: |
| Single | F | 605 | 75 | 1 |
| Single | L | 5,834 | 750 | 0 |
| 2 of 3 | F, F, empty | 1,259 | 150 | 2 |
| 2 of 3 | F, L, empty | 6,488 | 825 | 1 |
| 2 of 3 | L, L, empty | 11,717 | 1,500 | 0 |

For the mixed case the witness contains the empty item, B's L, A's F,
the script and a one-byte control block. With CompactSize prefixes the total
is `1 + 1 + 5780 + 551 + 153 + 2 = 6488`. The number of stateful signatures
counts selected slots. Determining fresh uses requires knowledge of the key,
message, previously verified signatures and signer state.

The estimator checks slot counts and computes lengths from public metadata.
It neither authenticates a signature nor reserves signing capacity. The eager Miniscript satisfier is
disabled for this key type. Wallet descriptors, signing and PSBT support are
outside this experiment.

## Reproduce

With a test-enabled build, run

```sh
cmake --build build --target test_bitcoin
ctest --test-dir build --output-on-failure -R '^(miniscript_shrincs_tests|miniscript_tests|pq_script_assets_tests|shrincs_tests|descriptor_tests)$'
```

[The native tests](../src/test/miniscript_shrincs_tests.cpp) compare the
[public single and composite fixtures](https://github.com/stutxo/shrincs-miniscript-review/blob/da777e5d9f0ed5f3f4aeae14efebae4295a9a5f3/vectors/leaves.json)
and exercise CompactSize transitions. [Hashcover's signed cases](../src/test/pq_script_assets_tests.cpp)
cover all three opcodes. These tests run locally without an external signer.
