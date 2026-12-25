#include "Syntax/Parser.h"

#include "llvm/ADT/StringSet.h"

using namespace plang;
using namespace plang::syntax;
using llvm::StringRef;

// Statements of PL/I (F) that Plang does not know yet, for better messages.
static bool isLaterStatement(StringRef name) {
  static const llvm::StringSet<> names = {
      "ALLOCATE", "BEGIN",   "CALL",    "CLOSE", "DELAY",    "DELETE",  "DO",      "ENTRY", "EXIT",   "FORMAT",
      "FREE",     "GET",     "GO",      "GOTO",  "IF",     "LOCATE",
      "ON",       "OPEN",    "PROC",    "PROCEDURE", "READ",
      "RETURN",   "REVERT",  "REWRITE", "SIGNAL", "STOP",  "UNLOCK",
      "WAIT",     "WRITE"};
  return names.contains(name);
}

static bool isFileAttribute(StringRef name) {
  return name == "FILE" || name == "STREAM" || name == "OUTPUT" ||
         name == "PRINT";
}

// Attributes of PL/I (F) that Plang does not know yet.
static bool isLaterAttribute(StringRef name) {
  static const llvm::StringSet<> names = {
      "ALIGNED",  "AREA",       "AUTOMATIC", "AUTO",        "BACKWARDS",
      "BASED",    "BINARY",     "BIN",       "BIT",         "BUFFERED",
      "BUILTIN",  "CELL",       "CHARACTER", "CHAR",        "COMPLEX",
      "CPLX",     "CONTROLLED", "CTL",       "DECIMAL",     "DEC",
      "DEFINED",  "DEF",        "DIRECT",    "ENTRY",       "ENVIRONMENT",
      "ENV",      "EVENT",      "EXCLUSIVE", "EXTERNAL",    "EXT",
      "FIXED",    "FLOAT",      "GENERIC",   "INITIAL",     "INIT",
      "INPUT",    "INTERNAL",   "INT",       "IRREDUCIBLE", "KEYED",
      "LABEL",    "LIKE",       "OFFSET",    "PACKED",      "PICTURE",
      "PIC",      "POINTER",    "PTR",       "POSITION",    "POS",
      "REAL",     "RECORD",     "REDUCIBLE", "RETURNS",     "SECONDARY",
      "SEQUENTIAL", "SETS",     "STATIC",    "TASK",        "TRANSIENT",
      "UNALIGNED", "UNBUFFERED", "UPDATE",   "USES",        "VARYING",
      "VAR"};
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
  bool declare(Procedure &procedure);
  bool display(Procedure &procedure);
  bool put(Procedure &procedure);
  bool putFile(Put &put);
  bool putSkip(Put &put);
  bool putList(Put &put);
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

bool Parser::declare(Procedure &procedure) {
  Declare declare;
  declare.loc = token().begin;
  advance();
  do {
    if (token().is('('))
      return error("declaring several names in parentheses is not supported "
                   "yet");
    if (token().kind == Token::Number)
      return error("structures are not supported yet");
    if (token().kind != Token::Identifier)
      return error("expected a name to declare");
    Declare::Item &item = declare.items.emplace_back();
    item.name = {token().begin, token().text};
    advance();
    if (token().is('('))
      return error("arrays are not supported yet");
    while (token().kind == Token::Identifier && isFileAttribute(token().text)) {
      item.attributes.push_back({token().begin, token().text});
      advance();
    }
    if (token().kind == Token::Identifier && isLaterAttribute(token().text))
      return error("the attribute " + token().text + " is not supported yet");
  } while (accept(','));
  procedure.body.push_back(std::move(declare));
  return endOfStatement("DECLARE");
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

// The options of PUT can come in any order, but only once each.
bool Parser::put(Procedure &procedure) {
  Put put;
  put.loc = token().begin;
  advance();
  bool any = false;
  while (token().kind == Token::Identifier) {
    const Token &option = token();
    bool known = true, repeated = false;
    if (option.is("FILE"))
      repeated = put.file.has_value();
    else if (option.is("SKIP"))
      repeated = put.skip.has_value();
    else if (option.is("LIST"))
      repeated = !put.items.empty();
    else
      known = false;
    if (!known) {
      if (option.is("DATA") || option.is("EDIT") || option.is("LINE") ||
          option.is("PAGE") || option.is("STRING"))
        return error("the option " + option.text +
                     " of PUT is not supported yet");
      break; // reported below, probably a missing semicolon
    }
    if (repeated)
      return error(option.text + " is given twice");
    advance();
    if (!(option.is("FILE")   ? putFile(put)
          : option.is("SKIP") ? putSkip(put)
                              : putList(put)))
      return false;
    any = true;
  }
  if (!any)
    return error("expected FILE, SKIP or LIST after PUT");
  if (!put.skip && put.items.empty())
    return error("this PUT statement needs SKIP or LIST");
  procedure.body.push_back(std::move(put));
  return endOfStatement("PUT");
}

bool Parser::putFile(Put &put) {
  if (!expect('(', "after FILE"))
    return false;
  if (token().kind != Token::Identifier)
    return error("expected the name of a file");
  put.file = Name{token().begin, token().text};
  advance();
  return expect(')', "after the name of the file");
}

bool Parser::putSkip(Put &put) {
  put.skip = 1;
  if (!accept('('))
    return true;
  if (token().kind != Token::Number || !token(1).is(')'))
    return error("only a whole number is supported in SKIP so far");
  unsigned lines;
  if (StringRef(token().text).getAsInteger(10, lines) || lines > 32767)
    return error("SKIP can move at most 32767 lines");
  if (lines == 0)
    return error("SKIP(0), printing over the same line, is not supported yet");
  put.skip = lines;
  advance();
  return accept(')');
}

bool Parser::putList(Put &put) {
  if (!expect('(', "after LIST"))
    return false;
  do {
    if (!constant(put.items.emplace_back()))
      return false;
  } while (accept(','));
  return expect(')', "or ',' after a list item");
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
    bool keyword = !isAssignment() && !token(1).is(':');
    if (keyword && (first.is("DECLARE") || first.is("DCL"))) {
      if (!declare(procedure))
        skipStatement();
    } else if (keyword && first.is("DISPLAY")) {
      if (!display(procedure))
        skipStatement();
    } else if (keyword && first.is("PUT")) {
      if (!put(procedure))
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
