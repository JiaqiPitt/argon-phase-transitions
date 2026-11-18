// A very small test kit.  A test program is a main() full of CHECKs that ends
// with  return report("name");  ctest takes a non-zero return as a failure.
#ifndef CHECK_H
#define CHECK_H
#include <cmath>
#include <cstdio>

inline int checksDone = 0;
inline int checksFailed = 0;

#define CHECK(condition)                                                              \
    do {                                                                              \
        ++checksDone;                                                                 \
        if (!(condition)) {                                                           \
            ++checksFailed;                                                           \
            std::printf("  FAILED %s:%d   %s\n", __FILE__, __LINE__, #condition);     \
        }                                                                             \
    } while (0)

#define CHECK_CLOSE(a, b, tolerance)                                                  \
    do {                                                                              \
        ++checksDone;                                                                 \
        double a_ = (a), b_ = (b), t_ = (tolerance);                                  \
        if (!(std::fabs(a_ - b_) <= t_)) {                                            \
            ++checksFailed;                                                           \
            std::printf("  FAILED %s:%d   %s = %.12g   %s = %.12g   allowed %g\n",    \
                        __FILE__, __LINE__, #a, a_, #b, b_, t_);                      \
        }                                                                             \
    } while (0)

#define CHECK_THROWS(statement, exception)                                            \
    do {                                                                              \
        ++checksDone;                                                                 \
        bool thrown_ = false;                                                         \
        try {                                                                         \
            statement;                                                                \
        } catch (const exception&) {                                                  \
            thrown_ = true;                                                           \
        } catch (...) {                                                               \
        }                                                                             \
        if (!thrown_) {                                                               \
            ++checksFailed;                                                           \
            std::printf("  FAILED %s:%d   %s did not throw %s\n", __FILE__, __LINE__, \
                        #statement, #exception);                                      \
        }                                                                             \
    } while (0)

inline void section(const char* title) {
    std::printf("- %s\n", title);
}

inline int report(const char* name) {
    std::printf("%s: %d checks, %d failed\n", name, checksDone, checksFailed);
    return checksFailed == 0 ? 0 : 1;
}

#endif
