#include <stdio.h>
#include <stdbool.h>
#include <string.h>

#define RELEX_IMPLEMENTATION
#include "relex.h"

#define SPC_IMPLEMENTATION
#include "spc.h"

/* AST */

typedef struct AST {
	enum {
		AST_NUMBER,
		AST_BIN_EXPR,
	} kind;

	union {
		struct {
			enum {
				AST_OP_ADD,
				AST_OP_SUB,
				AST_OP_MUL,
				AST_OP_DIV,
			} op;

			struct AST *lhs;
			struct AST *rhs;
		} bin_expr;

		double number;
	} as;
} AST;

AST *number(double num) {
	AST *n = malloc(sizeof(*n));
	n->kind = AST_NUMBER;
	n->as.number = num;
	return n;
}

AST *bin_expr(int op) {
	AST *n = malloc(sizeof(*n));
	n->kind = AST_BIN_EXPR;
	n->as.bin_expr.op = op;
	n->as.bin_expr.lhs = NULL;
	n->as.bin_expr.rhs = NULL;
	return n;
}

void ast_dump(AST *n) {
	switch (n->kind) {
	case AST_NUMBER:
		printf("%g", n->as.number);
		break;

	case AST_BIN_EXPR:
		printf("(");
		ast_dump(n->as.bin_expr.lhs);

		switch (n->as.bin_expr.op) {
			case AST_OP_ADD: printf(" + "); break;
			case AST_OP_SUB: printf(" - "); break;
			case AST_OP_MUL: printf(" * "); break;
			case AST_OP_DIV: printf(" / "); break;
		}

		ast_dump(n->as.bin_expr.rhs);
		printf(")");
	}
}

double ast_calc(AST *n) {
	switch (n->kind) {
	case AST_NUMBER:
		return n->as.number;

	case AST_BIN_EXPR:;
		double lhs = ast_calc(n->as.bin_expr.lhs);
		double rhs = ast_calc(n->as.bin_expr.rhs);

		switch (n->as.bin_expr.op) {
			case AST_OP_ADD: return lhs + rhs;
			case AST_OP_SUB: return lhs - rhs;
			case AST_OP_MUL: return lhs * rhs;
			case AST_OP_DIV: return lhs / rhs;
		}
	}
}

/* Parsers */

SPC_Result map_bin_op(void *data) {
	RLX_Result *res = data;
	switch (res->stream[res->matches[1].rm_so]) {
		case '+': return spc_ok(bin_expr(AST_OP_ADD), free);
		case '-': return spc_ok(bin_expr(AST_OP_SUB), free);
		case '*': return spc_ok(bin_expr(AST_OP_MUL), free);
		case '/': return spc_ok(bin_expr(AST_OP_DIV), free);
	}
}

SPC_Result map_num(void *data) {
	RLX_Result *res = data;
	char str[256] = {0};

	regmatch_t m = res->matches[1];
	memcpy(str, res->stream + m.rm_so, m.rm_eo - m.rm_so);

	char *end;
	double val = strtod(str, &end);
	return spc_ok(number(val), free);
}

SPC_Result fold_bin_expr(int _, void **args) {
	AST *n = args[1];
	n->as.bin_expr.lhs = args[0];
	n->as.bin_expr.rhs = args[2];
	return spc_ok(args[1], free);
}

typedef struct {
	RLX_Location loc;
	char msg[256];
} Error;

Error lerr;

SPC_Result err_bin_op(SPC_Result res) {
	RLX_Error *rerr = res.data;
	lerr.loc = rerr->loc;
	sprintf(lerr.msg, "incorrect operator `%c`", rerr->pattern[2]);
	res.data = &lerr;
	return res;
}

SPC_Result err_num(SPC_Result res) {
	RLX_Error *rerr = res.data;
	lerr.loc = rerr->loc;
	sprintf(lerr.msg, "incorrect number");
	res.data = &lerr;
	return res;
}

SPC_Result err_par(SPC_Result res) {
	RLX_Error *rerr = res.data;
	lerr.loc = rerr->loc;
	sprintf(lerr.msg, "unbalanced parenthesis");
	res.data = &lerr;
	return res;
}

#define RELEX(pattern, cnt) \
	rlx_parse("[[:space:]]*" pattern, cnt, REG_EXTENDED, 0)

int main(int argc, char *argv[]) {
	if (argc != 2) {
		fprintf(stderr, "provide an expression\n");
		return 1;
	}

	RLX_Scanner *s = rlx_scanner_from_string(argv[1]);

	SPC_Parser *expr = NULL;
	SPC_Parser *lazy_expr = spc_lazy(&expr);

	SPC_Parser *add = spc_map(map_bin_op, spc_map_err(err_bin_op, RELEX("([+])", 2)));
	SPC_Parser *sub = spc_map(map_bin_op, spc_map_err(err_bin_op, RELEX("([-])", 2)));
	SPC_Parser *mul = spc_map(map_bin_op, spc_map_err(err_bin_op, RELEX("([*])", 2)));
	SPC_Parser *div = spc_map(map_bin_op, spc_map_err(err_bin_op, RELEX("([/])", 2)));
	SPC_Parser *num = spc_map(map_num, spc_map_err(err_num, RELEX("([+-]?[0-9]+([.][0-9]+)?)", 3)));

	SPC_Parser *opar    = spc_map_err(err_par, RELEX("[(]", 1));
	SPC_Parser *cpar    = spc_map_err(err_par, RELEX("[)]", 1));
	SPC_Parser *par     = spc_between(opar, lazy_expr, cpar);
	SPC_Parser *value   = spc_choice(2, par, num);
	SPC_Parser *product = spc_chain_left(fold_bin_expr, value,   spc_choice(2, mul, div));
				expr    = spc_chain_left(fold_bin_expr, product, spc_choice(2, add, sub));

	SPC_Input input = rlx_spc_input(s);
	SPC_Result res = expr->parse(expr, &input);

	if (res.status == SPC_OK && *(*rlx_get_stream(s)) != '\0') {
		sprintf(lerr.msg, "invalid expression");
		res = spc_fatal(&lerr, NULL);
	}

	if (res.status == SPC_OK) {
		double calc = ast_calc(res.data);
		ast_dump(res.data);
		printf(" = %g\n", calc);
	} else {
		Error *err = res.data;
		printf("%s\n", err->msg);
	}

	return 0;
}
