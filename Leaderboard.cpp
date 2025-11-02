#include "Leaderboard.hpp"
#include <algorithm>
#include <chrono>

/**
 * @brief Constructor for RankingResult with top players, cutoffs, and elapsed time.
 */
RankingResult::RankingResult(const std::vector<Player>& top, const std::unordered_map<size_t, size_t>& cutoffs, double elapsed)
    : top_{ top }
    , cutoffs_{ cutoffs }
    , elapsed_{ elapsed }
{
}

namespace Offline {

    /**
     * @brief Uses an early-stopping version of heapsort to
     *        select and sort the top 10% of players in-place
     */
    RankingResult heapRank(std::vector<Player>& players) {
        auto start = std::chrono::high_resolution_clock::now();

        size_t n = players.size();
        size_t topCount = n / 10; // Top 10%, rounded down

        if (topCount == 0) {
            auto end = std::chrono::high_resolution_clock::now();
            double elapsed = std::chrono::duration<double, std::milli>(end - start).count();
            return RankingResult({}, {}, elapsed);
        }

        // Build max heap
        std::make_heap(players.begin(), players.end());

        // Extract top topCount elements
        std::vector<Player> top;
        top.reserve(topCount);

        for (size_t i = 0; i < topCount; ++i) {
            std::pop_heap(players.begin(), players.end() - i);
            top.push_back(players[n - 1 - i]);
        }

        // Sort the top elements in ascending order
        std::reverse(top.begin(), top.end());

        auto end = std::chrono::high_resolution_clock::now();
        double elapsed = std::chrono::duration<double, std::milli>(end - start).count();

        return RankingResult(top, {}, elapsed);
    }

    // Helper function for quickSelectRank
    size_t partition(std::vector<Player>& players, size_t left, size_t right) {
        // Use middle element as pivot
        size_t mid = left + (right - left) / 2;
        std::swap(players[mid], players[right]);
        Player pivot = players[right];

        size_t i = left;
        for (size_t j = left; j < right; ++j) {
            if (players[j] < pivot) {
                std::swap(players[i], players[j]);
                ++i;
            }
        }
        std::swap(players[i], players[right]);
        return i;
    }

    void quickSelectSortHelper(std::vector<Player>& players, size_t left, size_t right, size_t k) {
        if (left >= right) return;

        size_t pivotIndex = partition(players, left, right);

        if (pivotIndex >= k) {
            // Pivot is in top 10%, so everything to the right is also in top 10%
            // Sort the right partition with quicksort
            if (pivotIndex + 1 < right) {
                quickSelectSortHelper(players, pivotIndex + 1, right, k);
            }
            // Continue selecting on left partition
            if (pivotIndex > left) {
                quickSelectSortHelper(players, left, pivotIndex - 1, k);
            }
        }
        else {
            // Pivot is not in top 10%, recurse on right side only
            quickSelectSortHelper(players, pivotIndex + 1, right, k);
        }
    }

    /**
     * @brief Uses a mixture of quickselect/quicksort to
     *        select and sort the top 10% of players
     */
    RankingResult quickSelectRank(std::vector<Player>& players) {
        auto start = std::chrono::high_resolution_clock::now();

        size_t n = players.size();
        size_t topCount = n / 10; // Top 10%, rounded down

        if (topCount == 0) {
            auto end = std::chrono::high_resolution_clock::now();
            double elapsed = std::chrono::duration<double, std::milli>(end - start).count();
            return RankingResult({}, {}, elapsed);
        }

        // Find the kth smallest element (where k = n - topCount)
        // Everything from k onwards will be in the top 10%
        size_t k = n - topCount;

        quickSelectSortHelper(players, 0, n - 1, k);

        // Extract and sort the top 10%
        std::vector<Player> top(players.begin() + k, players.end());
        std::sort(top.begin(), top.end());

        auto end = std::chrono::high_resolution_clock::now();
        double elapsed = std::chrono::duration<double, std::milli>(end - start).count();

        return RankingResult(top, {}, elapsed);
    }
}

namespace Online {

    /**
     * @brief A helper method that replaces the minimum element
     * in a min-heap with a target value & preserves the heap
     */
    void replaceMin(PlayerIt first, PlayerIt last, Player& target) {
        if (first >= last) return;

        // Replace root with target
        *first = std::move(target);

        // Percolate down
        size_t heapSize = std::distance(first, last);
        size_t hole = 0;

        while (2 * hole + 1 < heapSize) {
            size_t leftChild = 2 * hole + 1;
            size_t rightChild = leftChild + 1;
            size_t minChild = leftChild;

            // Find the smaller child
            if (rightChild < heapSize && *(first + rightChild) < *(first + leftChild)) {
                minChild = rightChild;
            }

            // If current element is larger than min child, swap
            if (*(first + minChild) < *(first + hole)) {
                std::swap(*(first + hole), *(first + minChild));
                hole = minChild;
            }
            else {
                break;
            }
        }
    }

    /**
     * @brief Exhausts a stream of Players maintaining top reporting_interval players
     */
    RankingResult rankIncoming(PlayerStream& stream, const size_t& reporting_interval) {
        auto start = std::chrono::high_resolution_clock::now();

        std::vector<Player> heap;
        std::unordered_map<size_t, size_t> cutoffs;
        size_t playersProcessed = 0;

        // Fill initial heap with first reporting_interval players
        while (heap.size() < reporting_interval && stream.remaining() > 0) {
            heap.push_back(stream.nextPlayer());
            playersProcessed++;
        }

        // Make it a min-heap
        std::make_heap(heap.begin(), heap.end(), std::greater<Player>());

        // Record cutoff at first reporting interval
        if (playersProcessed % reporting_interval == 0) {
            cutoffs[playersProcessed] = heap.front().level_;
        }

        // Process remaining players
        while (stream.remaining() > 0) {
            Player incoming = stream.nextPlayer();
            playersProcessed++;

            // If incoming player is better than min in heap, replace it
            if (incoming > heap.front()) {
                replaceMin(heap.begin(), heap.end(), incoming);
            }

            // Record cutoff at reporting intervals
            if (playersProcessed % reporting_interval == 0) {
                cutoffs[playersProcessed] = heap.front().level_;
            }
        }

        // Record final cutoff if not already recorded
        if (cutoffs.find(playersProcessed) == cutoffs.end()) {
            cutoffs[playersProcessed] = heap.front().level_;
        }

        // Sort heap in ascending order
        std::sort_heap(heap.begin(), heap.end(), std::greater<Player>());

        auto end = std::chrono::high_resolution_clock::now();
        double elapsed = std::chrono::duration<double, std::milli>(end - start).count();

        return RankingResult(heap, cutoffs, elapsed);
    }
}