#ifndef RELEX_H_
#define RELEX_H_

#include <stdlib.h>
#include <stdio.h>
#include <regex.h>
#include "spc.h"

typedef struct {
	const char *file;
	size_t line;
	size_t col;
} RLX_Location;

typedef struct {
	RLX_Location loc;
	const char *pattern;
} RLX_Error;

typedef struct {
	struct {
		char *stream;
		RLX_Location loc;
	} *states;
	int stack_ptr;
} RLX_Scanner;

typedef struct {
	const char *stream;
	regmatch_t *matches;
	size_t count;
} RLX_Result;

RLX_Scanner *rlx_scanner_from_file(const char *filename);
RLX_Scanner *rlx_scanner_from_string(char *str);

SPC_Input rlx_spc_input(RLX_Scanner *self);
SPC_Parser *rlx_parse(const char *pattern, size_t count, int cflags, int eflags);

static inline char **rlx_get_stream(RLX_Scanner *s) {
	return &s->states[s->stack_ptr].stream;
}

static inline RLX_Location *rlx_get_loc(RLX_Scanner *s) {
	return &s->states[s->stack_ptr].loc;
}

#endif // RELEX_H_

#ifdef RELEX_IMPLEMENTATION

typedef struct {
	const char *pattern;
	regex_t regex;
	size_t count;
	int eflags;
} RLX_Parse;

RLX_Scanner *rlx_scanner_from_string(char *str) {
	RLX_Scanner *s = malloc(sizeof(*s));
	s->states = malloc(sizeof(*s->states) * 512);
	s->states[0].stream = str;
	s->states[0].loc.file = NULL;
	s->states[0].loc.line = 1;
	s->states[0].loc.col = 1;
	s->stack_ptr = 0;
	return s;
}

RLX_Scanner *rlx_scanner_from_file(const char *filename) {
	FILE *f = fopen(filename, "r");
	if (!f) return NULL;

	if (fseek(f, 0L, SEEK_END) != 0) {
		fclose(f);
		return NULL;
	}

	long size = ftell(f);
	if (size < 0) {
		fclose(f);
		return NULL;
	}

	rewind(f);

	char *str = malloc((size_t)size + 1);
	if (!str) {
		fclose(f);
		return NULL;
	}

	size_t bytes_read = fread(str, 1, (size_t)size, f);

	if (bytes_read != (size_t)size) {
		free(str);
		fclose(f);
		return NULL;
	}

	str[bytes_read] = '\0';

	fclose(f);

	RLX_Scanner *s = malloc(sizeof(*s));
	s->states = malloc(sizeof(*s->states) * 512);
	s->states[0].stream = str;
	s->states[0].loc.file = filename;
	s->states[0].loc.line = 1;
	s->states[0].loc.col = 1;
	s->stack_ptr = 0;

	return s;
}

void rlx_mark(void *self) {
	RLX_Scanner *s = self;
	s->states[s->stack_ptr + 1] = s->states[s->stack_ptr];
	s->stack_ptr++;
}

void rlx_unmark(void *self) {
    RLX_Scanner *s = self;
    s->states[s->stack_ptr - 1] = s->states[s->stack_ptr];
    s->stack_ptr--;
}

void rlx_rewind(void *self) {
    RLX_Scanner *s = self;
    s->stack_ptr--;
}

SPC_Input rlx_spc_input(RLX_Scanner *self) {
	return (SPC_Input){
		self,
		rlx_mark,
		rlx_unmark,
		rlx_rewind,
	};
}

RLX_Error *rlx_error(RLX_Location loc, const char *pattern) {
	static RLX_Error err;
	err.pattern = pattern;
	err.loc = loc;
	return &err;
}

SPC_Result rlx_parse_impl(SPC_Parser *self, SPC_Input *input) {
	RLX_Parse *ctx = self->ctx;
	regmatch_t pmatch[ctx->count];

	int result = regexec(
		&ctx->regex,
		*rlx_get_stream(input->self),
		ctx->count,
		pmatch,
		ctx->eflags
	);

	RLX_Location cloc = *rlx_get_loc(input->self);

	if (result == REG_NOMATCH)
		return spc_fail(rlx_error(cloc, ctx->pattern), NULL);

	if (result != 0)
		return spc_fatal(rlx_error(cloc, ctx->pattern), NULL);

	if (pmatch[0].rm_so != 0 || pmatch[0].rm_eo <= 0)
		return spc_fail(rlx_error(cloc, ctx->pattern), NULL);

	RLX_Scanner *s = input->self;
	RLX_Result *res = malloc(sizeof(*res));
	char *stream = *rlx_get_stream(s);

	size_t mem_size = sizeof(regmatch_t) * ctx->count;
	res->matches = malloc(mem_size);
	memcpy(res->matches, pmatch, mem_size);

	res->stream = stream;
	res->count = ctx->count;

	size_t endoff = res->matches[0].rm_eo;
	for (size_t i = 0; i < endoff; i++) {
		RLX_Location *loc = rlx_get_loc(s);
		if (stream[i] == '\n') {
			loc->line++;
			loc->col = 1;
		} else {
			loc->col++;
		}
	}

	*rlx_get_stream(s) += endoff;

	return spc_ok(res, NULL);
}

SPC_Parser *rlx_parse(const char *pattern, size_t count, int cflags, int eflags) {
	RLX_Parse *ctx = malloc(sizeof(*ctx));
	ctx->pattern = pattern;
	ctx->count = count;
	ctx->eflags = eflags;

	int result = regcomp(&ctx->regex, pattern, cflags);
    if (result != 0) {
        char error[256];
        regerror(result, &ctx->regex, error, sizeof(error));
        fprintf(stderr, "Relex error: %s\n", error);
		exit(1);
    }

	SPC_Parser *p = malloc(sizeof(*p));
	p->parse = rlx_parse_impl;
	p->destroy = spc_destroy;
	p->ctx = ctx;
	return p;
}

#endif // RELEX_IMPLEMENTATION
