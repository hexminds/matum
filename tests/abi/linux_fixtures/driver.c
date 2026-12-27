/* ADR-0053 S2 / TC-0178: Linux/GCC SysV interop driver (Linux host only). */
#include <stdint.h>

int64_t c_add(int64_t a, int64_t b) { return a + b; }

int64_t c_sum8(int64_t a0, int64_t a1, int64_t a2, int64_t a3,
               int64_t a4, int64_t a5, int64_t a6, int64_t a7) {
    return a0 + a1 + a2 + a3 + a4 + a5 + a6 + a7;
}

double c_fsum6(double a, double b, double c, double d, double e, double f) {
    return a + b + c + d + e + f;
}

int64_t m_add(int64_t, int64_t);
int64_t m_sum8(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
int64_t m_call_c(int64_t);
double m_fsum6(double, double, double, double, double, double);

int main(void) {
    if (m_add(9, 12) != 21)
        return 1;
    if (m_sum8(1, 2, 3, 4, 5, 6, 7, 8) != 36)
        return 2;
    if (m_call_c(10) != 48)
        return 3;
    if (m_fsum6(1.0, 2.0, 3.0, 4.0, 5.0, 6.0) != 21.0)
        return 4;
    return 0;
}
