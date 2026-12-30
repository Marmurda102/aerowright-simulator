#pragma once
// Solves many equations at once, such as "no air goes through any panel". (LU factorisation)

#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace aw::aero {

class DenseLu {
public:
    // a is a table of n x n numbers, row by row. False if there is no single answer.
    bool factor(std::vector<double> a, int n) {
        n_ = n;
        lu_ = std::move(a);
        piv_.assign(static_cast<std::size_t>(n), 0);
        for (int k = 0; k < n; ++k) {
            int p = k;
            double best = std::abs(at(k, k));
            for (int i = k + 1; i < n; ++i) {
                if (std::abs(at(i, k)) > best) {
                    best = std::abs(at(i, k));
                    p = i;
                }
            }
            if (best < 1e-300) return ok_ = false;
            piv_[static_cast<std::size_t>(k)] = p;
            if (p != k) {
                for (int j = 0; j < n; ++j) std::swap(at(k, j), at(p, j));
            }
            const double inv = 1.0 / at(k, k);
            for (int i = k + 1; i < n; ++i) {
                double& f = at(i, k);
                f *= inv;
                if (f == 0.0) continue;
                const double* rowK = &lu_[static_cast<std::size_t>(k) * n_];
                double* rowI = &lu_[static_cast<std::size_t>(i) * n_];
                for (int j = k + 1; j < n; ++j) rowI[j] -= f * rowK[j];
            }
        }
        return ok_ = true;
    }

    // b goes in, and the answer comes out in its place.
    void solve(std::vector<double>& b) const {
        const int n = n_;
        for (int k = 0; k < n; ++k) {
            const int p = piv_[static_cast<std::size_t>(k)];
            if (p != k) std::swap(b[static_cast<std::size_t>(k)], b[static_cast<std::size_t>(p)]);
        }
        for (int i = 0; i < n; ++i) {
            double s = b[static_cast<std::size_t>(i)];
            const double* row = &lu_[static_cast<std::size_t>(i) * n_];
            for (int j = 0; j < i; ++j) s -= row[j] * b[static_cast<std::size_t>(j)];
            b[static_cast<std::size_t>(i)] = s;
        }
        for (int i = n - 1; i >= 0; --i) {
            double s = b[static_cast<std::size_t>(i)];
            const double* row = &lu_[static_cast<std::size_t>(i) * n_];
            for (int j = i + 1; j < n; ++j) s -= row[j] * b[static_cast<std::size_t>(j)];
            b[static_cast<std::size_t>(i)] = s / row[i];
        }
    }

    [[nodiscard]] bool ok() const { return ok_; }
    [[nodiscard]] int size() const { return n_; }

private:
    double& at(int i, int j) { return lu_[static_cast<std::size_t>(i) * n_ + j]; }
    int n_ = 0;
    bool ok_ = false;
    std::vector<double> lu_;
    std::vector<int> piv_;
};

}  // namespace aw::aero
