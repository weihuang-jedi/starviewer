#ifndef MPAS_PARTITION_H
#define MPAS_PARTITION_H

#include <string>
#include <vector>
#include <fstream>
#include <algorithm>
#include <iostream>
#include <cmath>

class MpasPartition {
public:
    struct BoundaryEdge {
        int v1;
        int v2;
    };

    MpasPartition() = default;
    ~MpasPartition() = default;

    // Load partition file, auto-detect partition count if expected_partitions <= 0,
    // and precompute hierarchical colors with sub-group size q_count (default = 4).
    bool load(const std::string& filename, int expected_partitions = -1, int q_count = 4) {
        clear();

        int target_parts = expected_partitions;
        if (target_parts <= 0) {
            target_parts = parsePartitionCountFromFilename(filename);
        }

        std::ifstream infile(filename);
        if (!infile.is_open()) {
            std::cerr << "Error: Cannot open partition file: " << filename << std::endl;
            return false;
        }

        std::vector<int> cell_partitions;
        cell_partitions.reserve(655362);

        int part_id = 0;
        int max_part_seen = -1;
        while (infile >> part_id) {
            if (part_id < 0) {
                std::cerr << "Error: Negative partition ID found: " << part_id << std::endl;
                return false;
            }
            if (target_parts > 0 && part_id >= target_parts) {
                std::cerr << "Error: Partition ID " << part_id
                          << " exceeds expected count " << target_parts << std::endl;
                return false;
            }
            if (part_id > max_part_seen) {
                max_part_seen = part_id;
            }
            cell_partitions.push_back(part_id);
        }
        infile.close();

        if (cell_partitions.empty()) {
            std::cerr << "Error: Partition file is empty: " << filename << std::endl;
            return false;
        }

        return assign(cell_partitions, (target_parts > 0) ? target_parts : (max_part_seen + 1), q_count);
    }

    // Same, from the partition of each cell. Every value must be in [0, target_parts).
    bool assign(const std::vector<int>& cell_partitions, int target_parts, int q_count = 4) {
        clear();

        if (cell_partitions.empty() || target_parts <= 0) {
            std::cerr << "Error: Empty partition" << std::endl;
            return false;
        }
        for (int p : cell_partitions) {
            if (p < 0 || p >= target_parts) {
                std::cerr << "Error: Partition ID " << p << " is not in 0.." << target_parts - 1 << std::endl;
                return false;
            }
        }

        n_partitions_ = target_parts;
        n_cells_ = static_cast<int>(cell_partitions.size());

        // Save 1D cell -> partition lookup for boundary edge extraction
        cell_to_part_ = cell_partitions;

        // Count cells per partition (nic)
        nic_.assign(n_partitions_, 0);
        for (int p : cell_partitions) {
            nic_[p]++;
        }

        max_cells_per_partition_ = *std::max_element(nic_.begin(), nic_.end());

        // Allocate strided buffer and populate 0-based cell indices
        cells_by_part_.assign(n_partitions_ * max_cells_per_partition_, -1);
        std::vector<int> cursor(n_partitions_, 0);

        for (int c = 0; c < n_cells_; ++c) {
            int p = cell_partitions[c];
            int k = cursor[p]++;
            cells_by_part_[k + p * max_cells_per_partition_] = c; // 0-based cell index
        }

        // Precompute hierarchical HSV->RGB table (p = n_partitions_ / q_count, q = q_count)
        buildHierarchicalColors(q_count);

        loaded_ = true;
        return true;
    }

    // Rebuild color table on the fly if you want to switch grouping (e.g. q = 4 vs q = 8)
    void buildHierarchicalColors(int q_count) {
        if (n_partitions_ <= 0) return;

        // Fall back to flat grouping (q = 1) if q_count is invalid or doesn't divide evenly
        if (q_count <= 0 || (n_partitions_ % q_count != 0)) {
            q_count = 1;
        }

        q_count_ = q_count;
        p_count_ = n_partitions_ / q_count_;
        rgb_colors_.resize(n_partitions_ * 3);

        const float golden_ratio_conjugate = 0.61803398875f;
        const float sub_s4[4] = { 0.45f, 0.85f, 0.90f, 0.95f };
        const float sub_v4[4] = { 0.98f, 0.95f, 0.72f, 0.48f };

        for (int n = 0; n < n_partitions_; ++n) {
            int p_idx = n / q_count_;
            int q_idx = n % q_count_;

            float h = std::fmod(p_idx * golden_ratio_conjugate, 1.0f);
            float s = 0.85f;
            float val = 0.92f;

            if (q_count_ == 4) {
                s = sub_s4[q_idx];
                val = sub_v4[q_idx];
            } else if (q_count_ > 1) {
                float frac = static_cast<float>(q_idx) / static_cast<float>(q_count_ - 1);
                s = 0.45f + 0.50f * frac;   // 0.45 -> 0.95
                val = 0.98f - 0.50f * frac; // 0.98 -> 0.48
            }

            float r, g, b;
            hsv2rgb(h, s, val, r, g, b);

            rgb_colors_[3 * n + 0] = r;
            rgb_colors_[3 * n + 1] = g;
            rgb_colors_[3 * n + 2] = b;
        }
    }

    // Extract outer parent-group edges and inner sub-group edges from MPAS connectivity
    void buildBoundaryEdges(int nCells, int maxEdges,
                            const int* nEdgesOnCell,
                            const int* verticesOnCell,
                            const int* cellsOnCell)
    {
        parent_edges_.clear();
        sub_edges_.clear();
        if (!loaded_ || q_count_ <= 0 || nCells > static_cast<int>(cell_to_part_.size())) return;

        for (int c = 0; c < nCells; ++c) {
            int part_c = cell_to_part_[c];
            int parent_c = part_c / q_count_;
            int nEdges = nEdgesOnCell[c];

            for (int i = 0; i < nEdges; ++i) {
                int nbr = cellsOnCell[i + c * maxEdges] - 1; // 1-based -> 0-based

                // Draw each shared edge once (c < nbr)
                if (nbr >= 0 && nbr < nCells && c >= nbr) continue;

                int part_nbr = (nbr >= 0 && nbr < nCells) ? cell_to_part_[nbr] : -1;
                if (part_c == part_nbr) continue; // Interior edge within the same sub-partition

                int v1 = verticesOnCell[i + c * maxEdges] - 1;
                int v2 = verticesOnCell[((i + 1) % nEdges) + c * maxEdges] - 1;

                int parent_nbr = (part_nbr >= 0) ? (part_nbr / q_count_) : -1;
                if (parent_c != parent_nbr) {
                    parent_edges_.push_back({v1, v2}); // Outer boundary between p parent groups
                } else {
                    sub_edges_.push_back({v1, v2});    // Inner boundary between q sub-groups
                }
            }
        }
    }

    void clear() {
        n_partitions_ = 0;
        n_cells_ = 0;
        max_cells_per_partition_ = 0;
        p_count_ = 0;
        q_count_ = 0;
        nic_.clear();
        cells_by_part_.clear();
        cell_to_part_.clear();
        rgb_colors_.clear();
        parent_edges_.clear();
        sub_edges_.clear();
        loaded_ = false;
    }

    // Mesh & Partition Accessors
    bool isLoaded() const { return loaded_; }
    int numPartitions() const { return n_partitions_; }
    int numCells() const { return n_cells_; }
    const std::vector<int>& cellPartitions() const { return cell_to_part_; }
    int maxCellsPerPartition() const { return max_cells_per_partition_; }
    int numParentGroups() const { return p_count_; }
    int numSubGroups() const { return q_count_; }

    const int* nicPtr() const { return nic_.data(); }
    const int* cellsPtr() const { return cells_by_part_.data(); }

    int cellCount(int partition_id) const { return nic_[partition_id]; }
    int cellIndex(int partition_id, int k) const {
        return cells_by_part_[k + partition_id * max_cells_per_partition_];
    }

    // Boundary Edge Accessors
    const std::vector<BoundaryEdge>& parentEdges() const { return parent_edges_; }
    const std::vector<BoundaryEdge>& subEdges() const { return sub_edges_; }

    // Color Accessors (compatible with glColor3fv)
    const float* colorPtr(int partition_id) const {
        return &rgb_colors_[3 * partition_id];
    }

    void getColor(int partition_id, float& r, float& g, float& b) const {
        r = rgb_colors_[3 * partition_id + 0];
        g = rgb_colors_[3 * partition_id + 1];
        b = rgb_colors_[3 * partition_id + 2];
    }

private:
    static void hsv2rgb(float h, float s, float v, float& r, float& g, float& b) {
        int i = static_cast<int>(h * 6.0f);
        float f = h * 6.0f - i;
        float p = v * (1.0f - s);
        float q = v * (1.0f - f * s);
        float t = v * (1.0f - (1.0f - f) * s);

        switch (i % 6) {
            case 0: r = v; g = t; b = p; break;
            case 1: r = q; g = v; b = p; break;
            case 2: r = p; g = v; b = t; break;
            case 3: r = p; g = q; b = v; break;
            case 4: r = t; g = p; b = v; break;
            default: r = v; g = p; b = q; break;
        }
    }

    int parsePartitionCountFromFilename(const std::string& filename) const {
        size_t pos = filename.rfind(".part.");
        if (pos == std::string::npos) return -1;
        try {
            return std::stoi(filename.substr(pos + 6));
        } catch (...) {
            return -1;
        }
    }

    bool loaded_ = false;
    int n_partitions_ = 0;
    int n_cells_ = 0;
    int max_cells_per_partition_ = 0;
    int p_count_ = 0;
    int q_count_ = 0;

    std::vector<int> nic_;
    std::vector<int> cells_by_part_;
    std::vector<int> cell_to_part_;
    std::vector<float> rgb_colors_;
    std::vector<BoundaryEdge> parent_edges_;
    std::vector<BoundaryEdge> sub_edges_;
};

#endif // MPAS_PARTITION_H
