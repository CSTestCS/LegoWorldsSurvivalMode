// Stands in for a part of the compiler's library that has a web address in its text. It only words error messages.
#include <cstdarg>
#include <cstddef>

namespace __gnu_cxx {
// Knows %s, %zu and %%, like the original. A message that doesn't fit is cut short.
int __snprintf_lite(char* out, size_t size, const char* format, va_list args) {
    size_t n = 0; auto put = [&](char c) { if (n + 1 < size) out[n++] = c; };
    for (const char* f = format; *f; f++) {
        if (*f != '%') { put(*f); continue; }
        if (f[1] == 's') { for (const char* s = va_arg(args, const char*); *s; s++) put(*s); f++; }
        else if (f[1] == 'z' && f[2] == 'u') { char d[24]; int k = 0; size_t v = va_arg(args, size_t); do d[k++] = char('0' + v % 10); while (v /= 10); while (k) put(d[--k]); f += 2; }
        else { put('%'); if (f[1] == '%') f++; }
    }
    if (size) out[n] = 0;
    return int(n);
}
}
