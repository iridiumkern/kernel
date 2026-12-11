#include "../flanterm/src/flanterm.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

extern struct flanterm_context *flantermctx;

#ifdef __x86_64__
extern void write_serial(char a);
#endif

extern "C" __attribute__((noinline)) void putchar_ft(char c) {
	if (c == '\n') {
		char cr = '\r';
		flanterm_write(flantermctx, &cr, 1);
		#ifdef __x86_64__
		write_serial(cr);
		#endif
	}

	char buf[1];
	buf[0] = c;
	flanterm_write(flantermctx, buf, 1);
	#ifdef __x86_64__
	write_serial(buf[0]);
	#endif
	if (c == '\b') {
		char cr = ' ';
		flanterm_write(flantermctx, &cr, 1);
		#ifdef __x86_64__
		write_serial(cr);
		#endif
		cr = '\b';
		flanterm_write(flantermctx, &cr, 1);
		#ifdef __x86_64__
		write_serial(cr);
		#endif
	}
	if (c == '\t') {
		char cr = ' ';
		for (int i = 0; i < 4; i++) {
			flanterm_write(flantermctx, &cr, 1);
			#ifdef __x86_64__
			write_serial(cr);
			#endif
		}
	}
}

struct fmt_sink {
	void (*put)(fmt_sink *, char);
	char  *buf;
	size_t size;
	size_t n;
};

static void sink_console(fmt_sink *s, char c) {
	putchar_ft(c);
	s->n++;
}

static void sink_buffer(fmt_sink *s, char c) {
	if (s->size && s->n < s->size - 1)
		s->buf[s->n] = c;
	s->n++;
}

static void emit_pad(fmt_sink *s, char c, int count) {
	while (count-- > 0) s->put(s, c);
}

static void emit_num(fmt_sink *s, uint64_t v, unsigned base, bool upper, char sign, const char *prefix, int width, bool zero, bool left) {
	char tmp[24];
	const char *dg = upper ? "0123456789ABCDEF" : "0123456789abcdef";
	int nd = 0;

	if (v == 0) tmp[nd++] = '0';
	while (v) { tmp[nd++] = dg[v % base]; v /= base; }

	int plen = 0;
	while (prefix && prefix[plen]) plen++;

	int pad = width - nd - plen - (sign ? 1 : 0);
	if (pad < 0) pad = 0;

	if (!left && !zero) emit_pad(s, ' ', pad);
	if (sign) s->put(s, sign);
	for (int i = 0; i < plen; i++) s->put(s, prefix[i]);
	if (!left && zero)  emit_pad(s, '0', pad);
	while (nd) s->put(s, tmp[--nd]);
	if (left) emit_pad(s, ' ', pad);
}

static void vformat(fmt_sink *s, const char *fmt, va_list ap) {
	for (; *fmt; fmt++) {
		if (*fmt != '%') {
			s->put(s, *fmt);
			continue;
		}
		fmt++;

		// Flags
		bool zero = false, left = false, plus = false, alt = false, space = false;
		for (;; fmt++) {
			if      (*fmt == '0') zero  = true;
			else if (*fmt == '-') left  = true;
			else if (*fmt == '+') plus  = true;
			else if (*fmt == '#') alt   = true;
			else if (*fmt == ' ') space = true;
			else break;
		}

		// Width
		int width = 0;
		if (*fmt == '*') {
			width = va_arg(ap, int);
			if (width < 0) { left = true; width = -width; }
			fmt++;
		} else {
			while (*fmt >= '0' && *fmt <= '9')
				width = width * 10 + (*fmt++ - '0');
		}

		// Precision (used for %s)
		int prec = -1;
		if (*fmt == '.') {
			fmt++;
			prec = 0;
			if (*fmt == '*') {
				prec = va_arg(ap, int);
				fmt++;
			} else {
				while (*fmt >= '0' && *fmt <= '9')
					prec = prec * 10 + (*fmt++ - '0');
			}
		}

		// Length modifier: -2 hh, -1 h, 0 none, 1 l, 2 ll/z/j/t
		int lm = 0;
		for (;; fmt++) {
			if      (*fmt == 'l') lm = (lm == 1) ? 2 : 1;
			else if (*fmt == 'h') lm = (lm == -1) ? -2 : -1;
			else if (*fmt == 'z' || *fmt == 'j' || *fmt == 't') lm = 2;
			else break;
		}

		if (!*fmt) break; // dangling '%' at end of string

		switch (*fmt) {
			case 'c': {
				char c = (char)va_arg(ap, int);
				if (!left) emit_pad(s, ' ', width - 1);
				s->put(s, c);
				if (left) emit_pad(s, ' ', width - 1);
				break;
			}
			case 's': {
				const char *str = va_arg(ap, const char *);
				if (!str) str = "(null)";
				int len = 0;
				while (str[len] && (prec < 0 || len < prec)) len++;
				if (!left) emit_pad(s, ' ', width - len);
				for (int i = 0; i < len; i++) s->put(s, str[i]);
				if (left) emit_pad(s, ' ', width - len);
				break;
			}
			case 'd':
			case 'i': {
				long long v;
				if      (lm >= 1)  v = va_arg(ap, long long);
				else if (lm == -1) v = (short)va_arg(ap, int);
				else if (lm == -2) v = (signed char)va_arg(ap, int);
				else               v = va_arg(ap, int);

				char sign = plus ? '+' : (space ? ' ' : 0);
				uint64_t u = (uint64_t)v;
				if (v < 0) { sign = '-'; u = 0 - u; }
				emit_num(s, u, 10, false, sign, nullptr, width, zero && !left, left);
				break;
			}
			case 'u':
			case 'x':
			case 'X':
			case 'o': {
				unsigned long long v;
				if      (lm >= 1)  v = va_arg(ap, unsigned long long);
				else if (lm == -1) v = (unsigned short)va_arg(ap, unsigned int);
				else if (lm == -2) v = (unsigned char)va_arg(ap, unsigned int);
				else               v = va_arg(ap, unsigned int);

				unsigned base = (*fmt == 'u') ? 10 : (*fmt == 'o') ? 8 : 16;
				const char *prefix = nullptr;
				if (alt && v) {
					if      (*fmt == 'x') prefix = "0x";
					else if (*fmt == 'X') prefix = "0X";
					else if (*fmt == 'o') prefix = "0";
				}
				emit_num(s, v, base, *fmt == 'X', 0, prefix, width, zero && !left, left);
				break;
			}
			case 'p': {
				uint64_t v = (uint64_t)(uintptr_t)va_arg(ap, void *);
				emit_num(s, v, 16, false, 0, "0x", width, zero && !left, left);
				break;
			}
			case '%':
				s->put(s, '%');
				break;
			default:
				// Unknown conversion: echo it back so it's visible
				s->put(s, '%');
				s->put(s, *fmt);
				break;
		}
	}
}

extern "C" int vprintf(const char *fmt, va_list args) {
	fmt_sink s = { sink_console, nullptr, 0, 0 };
	vformat(&s, fmt, args);
	return (int)s.n;
}

extern "C" int printf(const char *fmt, ...) {
	va_list args;
	va_start(args, fmt);
	int ret = vprintf(fmt, args);
	va_end(args);
	return ret;
}

extern "C" int vsnprintf(char *buf, size_t size, const char *fmt, va_list args) {
	fmt_sink s = { sink_buffer, buf, size, 0 };
	vformat(&s, fmt, args);
	if (size)
		buf[s.n < size ? s.n : size - 1] = '\0';
	return (int)s.n; // like C99: length that would have been written
}

extern "C" int snprintf(char *buf, size_t size, const char *fmt, ...) {
	va_list args;
	va_start(args, fmt);
	int ret = vsnprintf(buf, size, fmt, args);
	va_end(args);
	return ret;
}