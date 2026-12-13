# spc.h

**spc.h** is a simple parser combinator library written in C without any external dependencies.

## Idea

The idea behind **spc.h** is to provide a simple parser combinator that is abstracted away from the lexer.

## Demo

To test my library, I decided to implement a math expression parser.

The parser uses the following grammar:

```
expr    ::= <product> { ('+' | '-') <product> }
value   ::= <number> | '(' <expr> ')'
product ::= <value> { ('*' | '/') <value> }
```

## relex.h

**relex.h** is a simple regex based lexer for spc.h that depends on POSIX `regex.h`. Use it if you don't need a sofisticated lexer.

See `calc_rlx.c` for a complete calculator built on relex.h + spc.h.
