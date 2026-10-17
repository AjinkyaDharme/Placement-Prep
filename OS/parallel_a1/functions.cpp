#include "functions.h"
#include <omp.h>
#include <vector>
#include <algorithm>
#include <iostream>
#include <fstream>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <array>

// ============================================
// COMPILER DIRECTIVES FOR SPEED
// ============================================
// Enable aggressive optimization flags
#pragma GCC optimize("O3,unroll-loops")

// Constants
const int MAX_STOCK_ID = 1000001;
const int IO_BUFFER_SIZE = 2 * 1024 * 1024; // 2MB Buffer for I/O tasks

// ============================================
// HELPER: FAST ITOA
// ============================================
// Writes integer 'value' to buffer 'str' and returns pointer to the next char.
inline char* fast_itoa(int value, char* str) {
    if (value == 0) {
        *str++ = '0';
        return str;
    }
    // Handle negative spread
    if (value < 0) {
        *str++ = '-';
        value = -value;
    }
    
    char* start = str;
    int num = value;
    while (num > 0) {
        *str++ = (num % 10) + '0';
        num /= 10;
    }
    std::reverse(start, str);
    return str;
}

// ============================================
// CORE LOGIC: UNSTUFFING & DECODING
// ============================================

struct OrderBookEntry {
    uint32_t stockID;
    bool orderType;
    uint8_t orderQty;
    uint8_t orderValue;
};

// Force inline to remove function call overhead
inline __attribute__((always_inline)) OrderBookEntry decodePacket(uint64_t packet) {
    OrderBookEntry entry;
    // Direct masking is faster than bitfields
    entry.stockID   = (uint32_t)(packet & 0xFFFFFFFF);
    entry.orderType = (bool)((packet >> 32) & 0x1);
    entry.orderQty  = (uint8_t)((packet >> 33) & 0xFF);
    entry.orderValue= (uint8_t)((packet >> 41) & 0xFF);
    return entry;
}

// Highly Optimized Unstuffing
inline __attribute__((always_inline)) uint64_t unstuffBits(uint64_t packet) {
    // 1. FAST PATH CHECK (The "Engine" Optimization)
    // Check for "11111" pattern. If not present, no stuffing occurred.
    // Logic: x & (x>>1) & (x>>2) & (x>>3) & (x>>4) is non-zero iff 5 consecutive 1s exist.
    
    uint64_t check = packet & (packet >> 1);
    check &= (check >> 2);
    // Combine remaining shifts. If 'check' overlaps with packet>>4, we have 5 ones.
    uint64_t hasFiveOnes = check & (packet >> 3) & (packet >> 4);

    // __builtin_expect((expr), 0) optimizes for the "false" case (likely path)
    if (__builtin_expect(hasFiveOnes == 0, 1)) {
        return packet;
    }

    // 2. SLOW PATH (Fallback for stuffed packets)
    uint64_t result = 0;
    int outputBitPos = 0;
    int consecutiveOnes = 0;

    // We process up to 64 bits or until we get the 49 needed bits
    for (int i = 0; i < 64 && outputBitPos < 49; i++) {
        bool bit = (packet >> i) & 0x1;
        if (bit) {
            consecutiveOnes++;
            result |= (1ULL << outputBitPos);
            outputBitPos++;
            if (consecutiveOnes == 5) {
                consecutiveOnes = 0;
                i++; // Skip the stuffed 0
            }
        } else {
            consecutiveOnes = 0;
            result |= (0ULL << outputBitPos); 
            outputBitPos++;
        }
    }
    return result;
}

// ============================================
// PART 1: UPDATE DISPLAY
// ============================================

struct StockInfoDisplay {
    uint32_t stockID;
    uint8_t lastSell;
    uint8_t lastBuy;
    bool active; 
};

struct SnapshotRow {
    uint32_t id;
    uint8_t sell;
    uint8_t buy;
    int spread; // Pre-calculated spread
};

void updateDisplay(const std::vector<uint64_t> &orderBook, int32_t freq) {
    size_t n = orderBook.size();
    if (n == 0) return;

    // 1. Parallel Decode
    // Decoupling decode from logic allows aggressive vectorization of the decode loop
    std::vector<OrderBookEntry> entries(n);
    #pragma omp parallel for schedule(static)
    for (size_t i = 0; i < n; i++) {
        uint64_t unstuffed = unstuffBits(orderBook[i]);
        entries[i] = decodePacket(unstuffed);
    }

    // 2. Serial Update with Background I/O Tasks
    #pragma omp parallel
    {
        #pragma omp single
        {
            // Direct Access Table (faster than hash map)
            std::vector<StockInfoDisplay> stockTable(MAX_STOCK_ID);
            
            // Dense list of active IDs to avoid iterating 1M entries
            std::vector<uint32_t> activeIDs;
            activeIDs.reserve(100002); 

            int snapIdx = 0;

            for (size_t i = 0; i < n; i++) {
                const auto& entry = entries[i];
                
                // Use pointer to avoid repeated array indexing
                StockInfoDisplay* info = &stockTable[entry.stockID];
                
                // Branch optimization: Check bool (predictable)
                if (!info->active) {
                    info->stockID = entry.stockID;
                    info->active = true;
                    activeIDs.push_back(entry.stockID);
                }

                if (entry.orderType) info->lastSell = entry.orderValue;
                else                 info->lastBuy = entry.orderValue;

                // Snapshot Check
                // (i + 1) % freq == 0 OR Last Element
                if ((i + 1) % freq == 0 || i == n - 1) {
                    
                    bool writeDuplicate = (i == n - 1 && n % freq == 0);

                    // COPY DATA: Extract state for the background task
                    std::vector<SnapshotRow> snapData;
                    snapData.reserve(activeIDs.size());

                    for (uint32_t id : activeIDs) {
                        const StockInfoDisplay& s = stockTable[id];
                        // Calculate spread HERE (Serial part) or in Task (Parallel part)?
                        // Doing it here simplifies the sort comparator later.
                        int spread = std::abs((int)s.lastSell - (int)s.lastBuy);
                        snapData.push_back({s.stockID, s.lastSell, s.lastBuy, spread});
                    }

                    // SPAWN BACKGROUND TASK
                    #pragma omp task firstprivate(snapData, snapIdx, writeDuplicate)
                    {
                        // 1. SORT
                        // Sort Logic: Decreasing spread. Ties: Larger ID gets lower index (descending ID).
                        std::sort(snapData.begin(), snapData.end(), 
                            [](const SnapshotRow& a, const SnapshotRow& b) {
                                if (a.spread != b.spread) return a.spread > b.spread;
                                return a.id > b.id;
                            });

                        // 2. BUFFERED WRITE
                        auto writeToFile = [&](const std::string& fname) {
                            FILE* fp = fopen(fname.c_str(), "w");
                            if (!fp) return;
                            
                            // Manual buffering for max speed
                            char* buffer = new char[IO_BUFFER_SIZE];
                            char* ptr = buffer;
                            char* end = buffer + IO_BUFFER_SIZE - 128; // Safety margin

                            for (const auto& row : snapData) {
                                // Flush if near full
                                if (ptr > end) {
                                    fwrite(buffer, 1, ptr - buffer, fp);
                                    ptr = buffer;
                                }
                                // Fast Int-to-String
                                ptr = fast_itoa(row.id, ptr);
                                *ptr++ = ' ';
                                ptr = fast_itoa(row.sell, ptr);
                                *ptr++ = ' ';
                                ptr = fast_itoa(row.buy, ptr);
                                *ptr++ = ' ';
                                ptr = fast_itoa(row.spread, ptr);
                                *ptr++ = '\n';
                            }
                            // Final Flush
                            if (ptr > buffer) {
                                fwrite(buffer, 1, ptr - buffer, fp);
                            }
                            
                            delete[] buffer;
                            fclose(fp);
                        };

                        writeToFile("snap_" + std::to_string(snapIdx) + ".txt");
                        if (writeDuplicate) {
                            writeToFile("snap_" + std::to_string(snapIdx + 1) + ".txt");
                        }
                    } // End Task

                    snapIdx++;
                    if (writeDuplicate) snapIdx++;
                }
            }
        } // End Single
    } // End Parallel
}

// ============================================
// PART 2: TOTAL AMOUNT TRADED
// ============================================

int64_t totalAmountTraded(const std::vector<uint64_t> &orderBook) {
    int64_t total = 0;
    
    // Simple reduction. The speed comes from the inlined 'unstuffBits' Fast Path.
    #pragma omp parallel for reduction(+:total) schedule(static)
    for (size_t i = 0; i < orderBook.size(); i++) {
        uint64_t unstuffed = unstuffBits(orderBook[i]);
        
        // Manual extraction to avoid struct overhead
        uint64_t qty = (unstuffed >> 33) & 0xFF;
        uint64_t val = (unstuffed >> 41) & 0xFF;
        
        total += qty * val;
    }
    return total;
}

// ============================================
// PART 3: ORDER STATS
// ============================================

struct StockStats {
    int64_t sumValue;
    int count;
    uint8_t minSell;
    uint8_t maxBuy;
    bool hasSell;
    bool hasBuy;
    bool active;
};

void printOrderStats(const std::vector<uint64_t> &orderBook) {
    // 1. Global Aggregation
    std::vector<StockStats> globalStats(MAX_STOCK_ID, {0, 0, 255, 0, false, false, false});
    std::vector<bool> globalActive(MAX_STOCK_ID, false);

    #pragma omp parallel
    {
        // 2. Thread-Local Storage
        std::vector<StockStats> localStats(MAX_STOCK_ID, {0, 0, 255, 0, false, false, false});
        std::vector<uint32_t> localSeen;
        localSeen.reserve(100002); 

        #pragma omp for schedule(static) nowait
        for (size_t i = 0; i < orderBook.size(); i++) {
            // Optimized Decode
            uint64_t unstuffed = unstuffBits(orderBook[i]);
            
            uint32_t id = (uint32_t)(unstuffed & 0xFFFFFFFF);
            bool isSell = (bool)((unstuffed >> 32) & 0x1);
            uint8_t val = (uint8_t)((unstuffed >> 41) & 0xFF);

            StockStats& s = localStats[id];
            
            if (!s.active) {
                s.active = true;
                localSeen.push_back(id);
            }

            s.sumValue += val;
            s.count++;

            if (isSell) {
                if (!s.hasSell || val < s.minSell) s.minSell = val;
                s.hasSell = true;
            } else {
                if (!s.hasBuy || val > s.maxBuy) s.maxBuy = val;
                s.hasBuy = true;
            }
        }

        // 3. Merge Local -> Global
        #pragma omp critical
        {
            for (uint32_t id : localSeen) {
                const StockStats& l = localStats[id];
                StockStats& g = globalStats[id];
                
                globalActive[id] = true;
                g.sumValue += l.sumValue;
                g.count += l.count;

                if (l.hasSell) {
                    if (!g.hasSell || l.minSell < g.minSell) g.minSell = l.minSell;
                    g.hasSell = true;
                }
                if (l.hasBuy) {
                    if (!g.hasBuy || l.maxBuy > g.maxBuy) g.maxBuy = l.maxBuy;
                    g.hasBuy = true;
                }
            }
        }
    }

    // 4. Output Generation
    std::vector<std::pair<uint32_t, StockStats>> validStocks;
    validStocks.reserve(100002);
    for (int i = 0; i < MAX_STOCK_ID; i++) {
        if (globalActive[i]) {
            validStocks.push_back({(uint32_t)i, globalStats[i]});
        }
    }

    std::sort(validStocks.begin(), validStocks.end(), 
        [](const auto& a, const auto& b){ return a.first < b.first; });

    FILE* fp = fopen("stats.txt", "w");
    if (fp) {
        // Use a large buffer for standard I/O
        char fileBuf[65536];
        setvbuf(fp, fileBuf, _IOFBF, sizeof(fileBuf));

        for (const auto& p : validStocks) {
            const StockStats& s = p.second;
            double avg = (s.count > 0) ? (double)s.sumValue / s.count : 0.0;

            fprintf(fp, "%u %d %d %.4f\n", 
                p.first, 
                s.hasSell ? s.minSell : 0, 
                s.hasBuy ? s.maxBuy : 0, 
                avg);
        }
        fclose(fp);
    }
}

