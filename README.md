# ContextVault

**Versioned local knowledge memory and budget-aware evidence compilation in C++20.**

ContextVault is an original, AI-assisted educational prototype that builds a compact evidence packet for language-model applications without invoking a language model. It keeps prior document revisions, searches a point-in-time snapshot, avoids repeated passages, and returns inspectable citations. It can abstain instead of generating unsupported answers.

## Quickstart (macOS/Linux)

Requires a C++20 compiler and Make; Python 3 is needed for testing/report generation. On macOS, install Apple's command-line tools with `xcode-select --install` if needed.

```sh
make
build/contextvault init demo.cvlt
build/contextvault ingest demo.cvlt pump "Pump manual" examples/manual-v1.txt
build/contextvault ingest demo.cvlt pump "Pump manual" examples/manual-v2.txt
build/contextvault ingest demo.cvlt upkeep "Maintenance" examples/maintenance.txt
build/contextvault compile demo.cvlt "pump pressure" 90
build/contextvault compile demo.cvlt "pump pressure" 90 --as-of 1
build/contextvault list demo.cvlt
build/contextvault read demo.cvlt 1
build/contextvault verify demo.cvlt
make test
```

The current snapshot selects the 10-bar revision. Revision 1 selects the historical 8-bar text. Every citation records document ID, global revision sequence, content fingerprint, zero-based chunk number, and inclusive one-based ASCII word offsets (e.g. `pump@2:HASH#0:words1-21`). The command `read` exposes the original revision for inspection. All output is JSON.

## System design

```text
 Local explicit text file
           |
       bounded validation ── exact idempotence
           |
  checksummed versioned store
           |
       as-of snapshot
           |
   document chunker (90 words / 15 overlap)
           |
  BM25 inverted postings ── query coverage filter
           |
  greedy diversity + freshness + budget compiler
           |
 citeable evidence JSON / explicit abstention
           |
  optional read-only stdio MCP adapter
```

- **Persistence**: a versioned binary format with bounded length-prefixed strings, monotonically increasing revisions, stable FNV-1a 64-bit content fingerprints and a payload integrity check. Writes use a temporary file and rename; repeated latest content/title is idempotent. Maximum 32 MiB store, 256 KiB per document, 10,000 revisions.
- **Temporal retrieval**: the latest revision for each ID at a requested global sequence forms an immutable snapshot. Older revisions remain available for review.
- **Inverted retrieval index**: exact ASCII alphanumeric lexical tokens (case-folded, no stemming), stop-word removal, BM25 with k1=1.2 and b=0.75; posting lists accumulate scores only for matching chunks. Multi-term chunks require at least 40% distinct-term overlap to pass the coverage gate.
- **Selection**: normalize relevance by maximum candidate score, then use 0.72 × relevance + 0.12 × relative revision freshness + 0.16 × novelty − 0.08 × prior selected chunks from that document. Novelty is one minus the maximum Jaccard similarity to selected chunks. Reject candidates at Jaccard ≥ 0.72. Greedily select only chunks that fit the remaining budget.
- **Cost accounting**: the budget is an intentionally transparent **estimated word unit**: ASCII words in the chunk, citation, and title plus three delimiters. This is not a model-specific BPE/LLM token count; callers should add a model-specific tokenizer before enforcing a real model input limit.
- **Abstention**: empty stores, stop-word-only queries, insufficient lexical coverage, and budgets too small for any match return an empty evidence packet with a reason. The engine returns source excerpts, not a factual verdict or answer.
- **Security boundary**: explicit CLI ingestion only. The optional adapter exposes no write operations, document paths, arbitrary command execution, or network calls. Retrieved text is untrusted evidence, never an instruction.

## Evaluation

```sh
make benchmark
python3 tools/report.py
open artifacts/benchmark.html   # macOS
```

Measured on the deterministic synthetic duplicate-heavy fixture, five queries, 100 estimated word units per query. Both methods share the same chunks, BM25 and coverage filter. Baseline selects only maximum relevance under the same budget.

| Metric | Diversified compiler | BM25-only baseline |
|---|---:|---:|
| Distinct gold evidence groups | 13 / 15 | 5 / 15 |
| Gold-group recall | 86.7% | 33.3% |
| Exact duplicate chunks selected | 0 | 11 |
| Selected chunks | 13 | 16 |
| Aggregate estimated budget used | 310 / 500 | 421 / 500 |

Mirror documents map to the same gold group as their guide. In the cooling scenario, two gold groups intentionally lack the query term. This illustrates an actual lexical recall failure, and the report includes per-topic outputs. These results only establish behavior on this engineered fixture; they do not demonstrate general superiority, deep semantic reasoning, or factual correctness.

## Optional local MCP integration

```sh
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements-mcp.txt
python mcp_bridge/server.py --store demo.cvlt
```

Configure a compatible stdio MCP client with the absolute Python interpreter, adapter script and store paths. The adapter's tools are `compile_context(query, word_budget=300, as_of=0)` and `revision_catalog()`. The database and binary are fixed by the local operator on startup. Only use stores whose contents you intend to share with the client; retrieved content is returned verbatim. Tool annotations declare read-only intent, not access control. The integration test exercises the actual MCP initialize/list/call flow over stdio and verifies the store remains byte-identical.

## Validation and limitations

`make test` runs the CLI regression suite and optional real MCP test (the latter is skipped if the SDK is not installed). Tests cover historical revisions, idempotence, stable citation coordinates, exact/near duplicate handling, strict budget accounting, abstention, invalid Unicode, bounds, checksum corruption, deterministic benchmark behavior, and read-only MCP behavior.

Design trade-offs:
- FNV and the file checksum detect accidental errors; neither provides cryptographic authenticity or protects against malicious rewriting. The storage format is single-writer, with no cross-process writer locking or crash-durable fsync guarantee. Use trusted local directories; no hostile multi-tenant deployment.
- Rebuilds the inverted index on each compile. Intended for modest local corpora, not production-scale millions of documents. Worst-case selection cost grows with candidates and selected chunks; no ANN/vector or distributed subsystem.
- Searches ASCII words only; valid UTF-8 can be stored but non-ASCII lexical retrieval is not implemented.
- Jaccard on term sets ignores ordering and can miss paraphrases or misclassify similar evidence. The coverage heuristic is not calibrated confidence. Last-revision sequence is a recency proxy, not real-time validity. Contextual conflict detection and model answer evaluation remain future work.

## Inspiration and attribution

Inspired at the conceptual level by the public project [Mirabase](https://github.com/mirabase/mirabase) and the general problem of local AI memory. No project code, UI, or documentation was copied. ContextVault is an independently designed, AI-assisted educational portfolio prototype with synthetic test data. It is not affiliated with or endorsed by Mirabase. BM25 and Jaccard similarity are established information-retrieval techniques.
