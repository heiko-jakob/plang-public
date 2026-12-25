#include "Syntax/Parser.h"

#include "llvm/ADT/StringSet.h"

using namespace plang;
using namespace plang::syntax;
using llvm::StringRef;

// Statements of PL/I (F) that Plang does not know yet, for better messages.
static bool isLaterStatement(StringRef name) {
  static const llvm::StringSet<> names = {
      "ALLOCATE", "BEGIN",   "CALL",    "CLOSE", "DCL",    "DECLARE",
      "DELAY",    "DELETE",  "DO",      "ENTRY", "EXIT",   "FORMAT",
      "FREE",     "GET",     "GO",      "GOTO",  "IF",     "LOCATE",
      "ON",       "OPEN",    "PROC",    "PROCEDURE", "PUT", "READ",
      "RETURN",   "REVERT",  "REWRITE", "SIGNAL", "STOP",  "UNLOCK",
      "WAIT",     "WRITE"};
  return names.contains(name);
}

namespace {
class Parser {
public:
  Parser(const std::vector<Token> &tokens, Diagnostics &diagnostics)
      : tokens(tokens), diagnostics(diagnostics) {}

  std::optional<Procedure> run();

private:
  // Every parse function returns false after reporting an error.
  bool procedureHeader(Procedure &procedure);
  bool body(Procedure &procedure);
  bool display(Procedure &procedure);
  bool constant(Constant &constant);

  const Token &token(size_t ahead = 0) const {
    return tokens[std::min(pos + ahead, tokens.size() - 1)];
  }
  bool accept(char symbol) { return token().is(symbol) && advance(); }
  bool accept(StringRef name) { return token().is(name) && advance(); }
  bool advance() {
    if (token().kind != Token::End)
      ++pos;
    return true;
  }
  bool error(const llvm::Twine &message) {
    diagnostics.error(token().begin, message);
    return false;
  }
  bool expect(char symbol, const llvm::Twine &where);
  bool endOfStatement(StringRef name);
  bool isAssignment() const;
  bool unsupported();
  void skipStatement();

  const std::vector<Token> &tokens;
  Diagnostics &diagnostics;
  size_t pos = 0;
};
} // namespace

bool Parser::expect(char symbol, const llvm::Twine &where) {
  return accept(symbol) ||
         error("expected '" + llvm::Twine(symbol) + "' " + where);
}

// A missing semicolon is reported where it belongs, and what follows is taken
// as the next statement.
bool Parser::endOfStatement(StringRef name) {
  if (accept(';'))
    return true;
  if (token().kind != Token::Identifier && token().kind != Token::End)
    return error("expected ';' at the end of the " + name + " statement");
  diagnostics.error(tokens[pos - 1].end,
                    "expected ';' at the end of the " + name + " statement");
  return true;
}

// Moves behind the next semicolon.
void Parser::skipStatement() {
  while (token().kind != Token::End && !accept(';'))
    advance();
}

// Tells an assignment from a statement that starts with a keyword, because
// keywords are not reserved: PUT = 1; and PUT(1) = 2; are assignments.
bool Parser::isAssignment() const {
  size_t ahead = 1;
  if (token(ahead).is('(')) {
    int depth = 0;
    do {
      if (token(ahead).kind == Token::End)
        return false;
      depth += token(ahead).is('(') - token(ahead).is(')');
      ++ahead;
    } while (depth > 0);
  }
  return token(ahead).is('=');
}

bool Parser::constant(Constant &constant) {
  if (token().kind != Token::String)
    return error("only character constants such as 'TEXT' are supported here "
                 "so far");
  constant = {token().begin, token().text};
  Loc end = token().end;
  advance();
  if (token().kind == Token::Identifier && token().begin == end)
    return error("bit constants are not supported yet");
  return true;
}

bool Parser::display(Procedure &procedure) {
  Display display;
  display.loc = token().begin;
  advance();
  if (!expect('(', "after DISPLAY") || !constant(display.message) ||
      !expect(')', "after the message"))
    return false;
  if (token().is("REPLY"))
    return error("REPLY is not supported yet");
  procedure.body.push_back(std::move(display));
  return endOfStatement("DISPLAY");
}

// Reports the statement at the current position.
bool Parser::unsupported() {
  const Token &first = token();
  if (first.is('%'))
    return error("compile-time statements are not supported yet");
  if (first.kind != Token::Identifier)
    return error("expected a statement");
  if (isAssignment())
    return error("assignments are not supported yet");
  if (token(1).is(':'))
    return error("labels and inner procedures are not supported yet");
  if (isLaterStatement(first.text))
    return error("the " + first.text + " statement is not supported yet");
  return error("'" + first.text + "' does not start a statement");
}

bool Parser::procedureHeader(Procedure &procedure) {
  if (token().kind != Token::Identifier || !token(1).is(':'))
    return error("expected a procedure, such as HELLO: PROCEDURE "
                 "OPTIONS(MAIN);");
  procedure.name = {token().begin, token().text};
  advance();
  advance();
  if (!accept("PROCEDURE") && !accept("PROC"))
    return error("expected PROCEDURE");
  if (token().is('('))
    return error("parameters are not supported yet");
  if (!token().is("OPTIONS"))
    return error("expected OPTIONS(MAIN): only main procedures are supported "
                 "so far");
  advance();
  if (!expect('(', "after OPTIONS"))
    return false;
  if (!accept("MAIN"))
    return error("only the option MAIN is supported so far");
  return expect(')', "after MAIN") && endOfStatement("PROCEDURE");
}

bool Parser::body(Procedure &procedure) {
  // Groups that Plang does not support yet are skipped, but their END must not
  // be taken for the end of the procedure.
  int skippedGroups = 0;
  while (true) {
    const Token &first = token();
    if (first.kind == Token::End)
      return error("expected END; to close procedure " + procedure.name.text);
    if (accept(';'))
      continue; // the empty statement

    if (first.is("END") && !isAssignment() && !token(1).is(':')) {
      advance();
      bool named = token().kind == Token::Identifier;
      // END with the name of the procedure also closes the groups inside.
      if (skippedGroups > 0 && !(named && token().is(procedure.name.text))) {
        --skippedGroups;
        skipStatement();
        continue;
      }
      if (named) {
        if (!token().is(procedure.name.text))
          error("this END names " + token().text + ", but the procedure is " +
                procedure.name.text);
        advance();
      }
      return endOfStatement("END");
    }

    size_t begin = pos;
    if (first.is("DISPLAY") && !isAssignment() && !token(1).is(':')) {
      if (!display(procedure))
        skipStatement();
    } else {
      unsupported();
      skipStatement();
      for (size_t i = begin; i < pos; ++i) {
        bool starts = i == begin || tokens[i - 1].is(':') ||
                      tokens[i - 1].is("THEN") || tokens[i - 1].is("ELSE");
        if (starts && (tokens[i].is("DO") || tokens[i].is("BEGIN") ||
                       tokens[i].is("PROC") || tokens[i].is("PROCEDURE")))
          ++skippedGroups;
      }
    }
  }
}

std::optional<Procedure> Parser::run() {
  Procedure procedure;
  if (!procedureHeader(procedure) || !body(procedure))
    return std::nullopt;
  if (token().kind != Token::End) {
    error("only one procedure per file is supported so far");
    return std::nullopt;
  }
  return procedure;
}

std::optional<Procedure> plang::parse(const std::vector<Token> &tokens,
                                      Diagnostics &diagnostics) {
  return Parser(tokens, diagnostics).run();
}
