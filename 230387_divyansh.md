# CS253 Assignment 1: Memory-Efficient Versioned File Indexer

**Author:** Divyansh Yadav  
**Roll Number:** 230387  
**Course:** CS253 — Software Development and Operations  
**Date:** March 10, 2026

---

## Table of Contents

1. [Overview](#overview)
2. [Problem Statement](#problem-statement)
3. [Design Architecture](#design-architecture)
4. [C++ Feature Checklist](#c-feature-checklist)
5. [File Structure](#file-structure)
6. [Build Instructions](#build-instructions)
7. [Usage & CLI Reference](#usage--cli-reference)
8. [Query Types](#query-types)
9. [Buffer Boundary Handling](#buffer-boundary-handling)
10. [Performance Analysis](#performance-analysis)
11. [Bonus Feature: Frequency Histogram](#bonus-feature-frequency-histogram)
12. [Test Results](#test-results)
13. [Design Decisions & Trade-offs](#design-decisions--trade-offs)
14. [Error Handling](#error-handling)
15. [Assumptions](#assumptions)

---

## Overview

This project implements a **memory-efficient, versioned file indexer** in C++ that processes large text files (100+ MB) incrementally using a fixed-size buffer. The system builds a word-level frequency index for each file version and supports multiple analytical queries including word count, frequency difference between versions, and top-K most frequent words.

The entire implementation resides in a single source file (`230387_divyansh.cpp`) and compiles to an `analyzer` executable that accepts standard CLI arguments.

---

## Problem Statement

Given large log files that cannot (or should not) be loaded entirely into memory, the system must:

1. Read files using a **fixed-size buffer** (256–1024 KB) to limit memory usage.
2. Build a **word-level index** mapping each unique word to its frequency.
3. Handle **case-insensitive** matching (e.g., `ERROR`, `error`, `Error` are the same word).
4. Handle **words split across buffer boundaries** correctly.
5. Support **multiple file versions** in a single execution context.
6. Answer **three query types**: word count, diff, top-K.

---

## Design Architecture

The system follows an **Object-Oriented design** with logically separated classes:

```
┌──────────────────────────────────────────────────────────┐
│                       main()                             │
│   Parses CLI args → builds indices → dispatches query    │
└────────────┬─────────────────────────────────────────────┘
             │
    ┌────────▼────────┐    ┌──────────────────┐
    │  BufferReader    │───▶│  VersionIndex    │
    │  (file I/O)      │    │  (word freq map) │
    └─────────────────┘    └────────┬─────────┘
                                    │
                           ┌────────▼─────────┐
                           │ VersionManager    │
                           │ (multi-version    │
                           │  storage)         │
                           └────────┬──────────┘
                                    │
                     ┌──────────────▼──────────────┐
                     │    Query (abstract base)     │
                     ├──────────┬──────────┬────────┤
                     │WordCount │  Diff    │ TopK   │  HistogramQuery
                     │Query     │  Query   │ Query  │  (Bonus)
                     └──────────┴──────────┴────────┘
```

### Class Responsibilities

| Class | Responsibility |
|-------|---------------|
| `BufferReader` | Reads files in fixed-size chunks; extracts alphanumeric words; handles buffer boundary splits |
| `VersionIndex` | Stores word → frequency mapping for a single version using `std::unordered_map` |
| `VersionManager` | Manages multiple `VersionIndex` instances keyed by version ID |
| `Query` (abstract) | Defines the interface (`execute()`) for all query types |
| `WordCountQuery` | Returns the frequency of a specific word in a version |
| `DiffQuery` | Returns the frequency difference of a word between two versions |
| `TopKQuery` | Returns the top-K most frequent words in a version |
| `HistogramQuery` | (Bonus) Displays a frequency distribution histogram |
| `CLIArgs` | Simple struct for parsed command-line arguments |

---

## C++ Feature Checklist

| Requirement | Implementation | Location |
|------------|---------------|----------|
| **Inheritance** | `Query` abstract base class; `WordCountQuery`, `DiffQuery`, `TopKQuery`, `HistogramQuery` derive from it | Lines ~155–250 |
| **Polymorphism** | `Query::execute()` is a pure virtual function; each derived class overrides it | `virtual void execute() = 0` |
| **Operator Overloading** | `VersionIndex::operator+=` (merge indices) and `operator<<` (stream output) | Lines ~78–89 |
| **Exception Handling** | `try/catch/throw` for file errors, invalid arguments, missing versions | Throughout |
| **Templates** | `getTopK<MapType>()` function template works with any map-like container | Lines ~33–50 |
| **Efficient Data Structures** | `std::unordered_map` for O(1) average word lookups | `VersionIndex` |

---

## File Structure

```
230387_divyansh/
├── 230387_divyansh.cpp       # Complete C++ source code
├── 230387_divyansh.md        # This README
├── 230387_divyansh.pdf       # LaTeX-compiled report (2–3 pages)
├── 230387_divyansh.jpg       # Execution screenshot
├── test_logs.txt             # Dataset 1 (not modified)
└── verbose_logs.txt          # Dataset 2 (not modified)
```

---

## Build Instructions

### Prerequisites
- g++ (with C++11 or later support)
- macOS / Linux / WSL

### Compilation

```bash
g++ -O2 230387_divyansh.cpp -o analyzer
```

The `-O2` flag enables optimizations for better runtime performance on large files.

---

## Usage & CLI Reference

### General Syntax

```bash
./analyzer [OPTIONS]
```

### Supported Arguments

| Argument | Description | Required For |
|----------|-------------|-------------|
| `--file <path>` | Input file path | word, top, histogram |
| `--file1 <path>` | First file for diff | diff |
| `--file2 <path>` | Second file for diff | diff |
| `--version <id>` | Version identifier | word, top, histogram |
| `--version1 <id>` | Version ID for file1 | diff |
| `--version2 <id>` | Version ID for file2 | diff |
| `--buffer <kb>` | Buffer size in KB (256–1024) | All |
| `--query <type>` | Query type: `word`, `diff`, `top`, `histogram` | All |
| `--word <token>` | Word to search (case-insensitive) | word, diff |
| `--top <k>` | Number of top results | top |
| `--buckets <n>` | Number of histogram buckets (default: 5) | histogram |

---

## Query Types

### 1. Word Count Query

Returns the frequency of a specific word in a file version.

```bash
./analyzer --file test_logs.txt --version v1 --buffer 256 --query word --word error
```

**Output:**
```
Version: v1
Count: 605079
Buffer Size (KB): 256
Execution Time (s): 1.01591
```

### 2. Top-K Query

Returns the K most frequent words in a file version, sorted by frequency (descending).

```bash
./analyzer --file test_logs.txt --version v1 --buffer 256 --query top --top 10
```

**Output:**
```
Top-10 words in version v1:
devops 1209558
debug 605150
error 605079
info 604266
warning 604149
orderservice 484437
paymentservice 484078
authservice 483842
searchservice 483162
userservice 483125
Buffer Size (KB): 256
Execution Time (s): 1.05378
```

### 3. Difference Query

Returns the frequency difference of a word between two file versions (v2 - v1).

```bash
./analyzer --file1 test_logs.txt --version1 v1 --file2 verbose_logs.txt --version2 v2 --buffer 256 --query diff --word error
```

**Output:**
```
Difference (v2 - v1): -495377
Buffer Size (KB): 256
Execution Time (s): 2.28598
```

### 4. Histogram Query (Bonus)

Displays a frequency distribution histogram for all words in a version.

```bash
./analyzer --file test_logs.txt --version v1 --buffer 256 --query histogram --buckets 5
```

---

## Buffer Boundary Handling

A critical aspect of the buffer-based approach is correctly handling words that are split across two consecutive buffer reads. The implementation uses a **carry-over** mechanism:

1. While processing the buffer, characters are accumulated into a `currentWord` string.
2. If the buffer ends while `currentWord` is non-empty (mid-word), it is preserved in a `carryOver` variable.
3. When the next buffer chunk is read, `carryOver` is prepended to the first word found.
4. After all chunks are read, any remaining `carryOver` is flushed as the final word.

This ensures 100% correctness regardless of buffer size (verified with all test cases at 256 KB buffer).

---

## Performance Analysis

### Runtime (on ~113 MB `test_logs.txt`, buffer = 256 KB)

| Query | Execution Time |
|-------|---------------|
| Word count (single file) | ~1.0–1.3 s |
| Top-10 (single file) | ~1.0–1.3 s |
| Diff (two files) | ~2.2–2.8 s |

### Memory Efficiency

- **Buffer:** Fixed at user-specified size (256–1024 KB)
- **Index:** Uses `std::unordered_map<std::string, int>` — stores only unique words
- The number of unique words in the log files is small (~40–60 words), so the index itself is negligible in memory
- The file is **never fully loaded into memory**; only one buffer-sized chunk exists at any time

### Complexity

| Operation | Time Complexity |
|-----------|----------------|
| File indexing | O(N) where N = file size in bytes |
| Word count lookup | O(1) average (hash map) |
| Top-K extraction | O(U log K) where U = unique words |
| Diff query | O(1) after both indices are built |

---

## Bonus Feature: Frequency Histogram

The `histogram` query type (bonus) computes a frequency distribution of all words in a version:

- Divides the frequency range `[min_freq, max_freq]` into `--buckets` equal-width buckets
- Counts how many unique words fall into each bucket
- Useful for understanding the frequency distribution and identifying outliers

**Usage:**
```bash
./analyzer --file test_logs.txt --version v1 --buffer 256 --query histogram --buckets 5
```

---

## Test Results

All provided test cases pass with **exact output matches**:

| Test | Expected | Actual | Status |
|------|----------|--------|--------|
| word count: `error` | 605079 | 605079 | ✅ PASS |
| word count: `DEVOPs` | 1209558 | 1209558 | ✅ PASS |
| word count: `DEVOPS` | 1209558 | 1209558 | ✅ PASS |
| top-10 words | (see test_cases.txt) | Exact match | ✅ PASS |
| diff: `error` (v2 - v1) | -495377 | -495377 | ✅ PASS |
| diff: `request` (v2 - v1) | -247648 | -247648 | ✅ PASS |

---

## Design Decisions & Trade-offs

1. **Single-file design:** All code is in one `.cpp` file as required by submission guidelines, but classes are logically separated with clear documentation headers.

2. **`unordered_map` over `map`:** Chosen for O(1) average lookup time. Since we don't need sorted keys for most queries, the hash map is faster.

3. **`partial_sort` for Top-K:** Instead of fully sorting all words, `std::partial_sort` is used to extract only the top-K elements in O(U log K) time, which is more efficient than O(U log U) full sort.

4. **Raw `char[]` buffer:** Used instead of `std::vector<char>` for the read buffer to minimize overhead and match the assignment's spirit of explicit memory management.

5. **Case-insensitive matching:** All words are lowercased at index time (during `buildIndex`), so queries are automatically case-insensitive regardless of input case.

6. **Move semantics:** `VersionIndex` objects are moved (not copied) into the `VersionManager` to avoid expensive copy operations on large frequency maps.

---

## Error Handling

The program handles the following error conditions gracefully:

- **File not found:** Throws `std::runtime_error` with descriptive message
- **Invalid buffer size:** Throws `std::invalid_argument` if outside 256–1024 KB range
- **Missing CLI arguments:** Specific error messages for each missing required argument
- **Unknown query type:** Lists supported query types in error message
- **Version not found:** Throws when querying a version that hasn't been indexed

All exceptions are caught in `main()` and displayed via `std::cerr`.

---

## Assumptions

1. **Words** are defined as maximal sequences of alphanumeric characters (`[a-zA-Z0-9]+`).
2. All non-alphanumeric characters (spaces, punctuation, brackets, colons, etc.) are treated as delimiters.
3. The input datasets (`test_logs.txt`, `verbose_logs.txt`) are not modified.
4. The program outputs timing and buffer information after query results, matching the expected format.
