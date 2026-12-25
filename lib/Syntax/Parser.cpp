#include "Syntax/Parser.h"

#include "llvm/ADT/StringSet.h"
#include "llvm/ADT/StringSwitch.h"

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

// Returns the full form of an abbreviated attribute.
static StringRef fullAttribute(StringRef name) {
  return llvm::StringSwitch<StringRef>(name)
      .Case("AUTO", "AUTOMATIC")
      .Case("BIN", "BINARY")
      .Case("CHAR", "CHARACTER")
      .Case("CPLX", "COMPLEX")
      .Case("CTL", "CONTROLLED")
      .Case("DEC", "DECIMAL")
      .Case("DEF", "DEFINED")
      .Case("ENV", "ENVIRONMENT")
      .Case("EXT", "EXTERNAL")
      .Case("INIT", "INITIAL")
      .Case("INT", "INTERNAL")
      .Case("PIC", "PICTURE")
      .Case("POS", "POSITION")
      .Case("PTR", "POINTER")
      .Case("VAR", "VARYING")
      .Default(name);
}

// Attributes are known by their full form here.
static bool isAttribute(StringRef name) {
  static const llvm::StringSet<> names = {
      "AUTOMATIC", "BINARY", "DECIMAL",  "FILE",   "FIXED", "FLOAT",
      "INITIAL",   "OUTPUT", "INTERNAL", "PRINT",  "REAL",  "STREAM"};
  return names.contains(name);
}

// Attributes of PL/I (F) that Plang does not know yet.
static bool isLaterAttribute(StringRef name) {
  static const llvm::StringSet<> names = {
      "ALIGNED",    "AREA",        "BACKWARDS",   "BASED",       "BIT",
      "BUFFERED",   "BUILTIN",     "CELL",        "CHARACTER",   "COMPLEX",
      "CONTROLLED", "DEFINED",     "DIRECT",      "ENTRY",       "ENVIRONMENT",
      "EVENT",      "EXCLUSIVE",   "EXTERNAL",    "GENERIC",     "INPUT",
      "IRREDUCIBLE", "KEYED",      "LABEL",       "LIKE",        "OFFSET",
      "PACKED",     "PICTURE",     "POINTER",     "POSITION",    "RECORD",
      "REDUCIBLE",  "RETURNS",     "SECONDARY",   "SEQUENTIAL",  "SETS",
      "STATIC",     "TASK",        "TRANSIENT",   "UNALIGNED",   "UNBUFFERED",
      "UPDATE",     "USES",        "VARYING"};
  return names.contains(name);
}

// How tightly an infix operator binds, or 0. The prefix operators and ** come
// before all others and are taken from right to left.
static int priority(const Token &token) {
  if (token.kind != Token::Symbol)
    return 0;
  return llvm::StringSwitch<int>(token.text)
      .Case("|", 1)
      .Case("&", 2)
      .Cases({"=", "<", ">", "<=", ">=", "^=", "^<", "^>"}, 3)
      .Case("||", 4)
      .Cases({"+", "-"}, 5)
      .Cases({"*", "/"}, 6)
      .Default(0);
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
  bool assign(Procedure &procedure);
  bool declare(Procedure &procedure);
  bool declareItem(std::vector<Declare::Item> &items);
  bool attributes(std::vector<Declare::Attribute> &attributes);
  bool display(Procedure &procedure);
  bool put(Procedure &procedure);
  bool putFile(Put &put);
  bool putSkip(Put &put);
  bool putList(Put &put);
  bool expression(Expression &result, int lowest = 1);
  bool factor(Expression &result);
  bool reference(Expression &result);
  bool arguments(std::vector<Expression> &result);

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
  Expression operation(Expression::Kind kind) {
    Expression result{kind, token().begin, token().text, {}};
    advance();
    return result;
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
  return token(ahead).is('=') || token(ahead).is(',');
}

bool Parser::arguments(std::vector<Expression> &result) {
  if (!accept('('))
    return true;
  do {
    if (!expression(result.emplace_back()))
      return false;
  } while (accept(','));
  return expect(')', "or ',' after an argument");
}

bool Parser::reference(Expression &result) {
  if (token().kind != Token::Identifier)
    return error("expected a name");
  result = operation(Expression::Reference);
  return arguments(result.operands);
}

bool Parser::factor(Expression &result) {
  const Token &first = token();
  if (first.is('+') || first.is('-') || first.is('^')) {
    result = operation(Expression::Prefix);
    return factor(result.operands.emplace_back());
  }

  if (first.is('(')) {
    advance();
    if (!expression(result) || !expect(')', "to close the parentheses"))
      return false;
  } else if (first.kind == Token::Number) {
    result = operation(Expression::Number);
  } else if (first.kind == Token::String) {
    result = operation(Expression::String);
    if (token().kind == Token::Identifier && token().begin == first.end)
      return error("bit constants are not supported yet");
  } else if (first.kind == Token::Identifier) {
    if (!reference(result))
      return false;
  } else {
    return error("expected a value");
  }

  if (token().is("**")) {
    Expression power = operation(Expression::Infix);
    power.operands.push_back(std::move(result));
    if (!factor(power.operands.emplace_back()))
      return false;
    result = std::move(power);
  }
  return true;
}

// Reads operators of the priority "lowest" and above.
bool Parser::expression(Expression &result, int lowest) {
  if (!factor(result))
    return false;
  while (int current = priority(token())) {
    if (current < lowest)
      break;
    Expression infix = operation(Expression::Infix);
    infix.operands.push_back(std::move(result));
    if (!expression(infix.operands.emplace_back(), current + 1))
      return false;
    result = std::move(infix);
  }
  return true;
}

bool Parser::assign(Procedure &procedure) {
  Assign assign;
  assign.loc = token().begin;
  do {
    if (!reference(assign.targets.emplace_back()))
      return false;
  } while (accept(','));
  if (!expect('=', "after the variable") || !expression(assign.value))
    return false;
  if (token().is(','))
    return error("BY NAME is not supported yet");
  procedure.body.push_back(std::move(assign));
  return endOfStatement("assignment");
}

bool Parser::attributes(std::vector<Declare::Attribute> &attributes) {
  while (token().kind == Token::Identifier) {
    StringRef name = fullAttribute(token().text);
    if (isLaterAttribute(name))
      return error("the attribute " + name + " is not supported yet");
    if (!isAttribute(name))
      break; // reported by the caller, probably a missing semicolon
    Declare::Attribute &attribute = attributes.emplace_back();
    attribute.name = {token().begin, name.str()};
    advance();
    if (!arguments(attribute.arguments))
      return false;
  }
  return true;
}

// Reads a name, or several in parentheses, and the attributes behind it.
bool Parser::declareItem(std::vector<Declare::Item> &items) {
  size_t first = items.size();
  if (accept('(')) {
    do {
      if (!declareItem(items))
        return false;
    } while (accept(','));
    if (!expect(')', "or ',' after a name"))
      return false;
  } else {
    if (token().kind == Token::Number)
      return error("structures are not supported yet");
    if (token().kind != Token::Identifier)
      return error("expected a name to declare");
    items.push_back({{token().begin, token().text}, {}});
    advance();
  }
  if (token().is('('))
    return error("arrays are not supported yet");
  std::vector<Declare::Attribute> shared;
  if (!attributes(shared))
    return false;
  for (size_t i = first; i < items.size(); ++i)
    items[i].attributes.insert(items[i].attributes.end(), shared.begin(),
                               shared.end());
  return true;
}

bool Parser::declare(Procedure &procedure) {
  Declare declare;
  declare.loc = token().begin;
  advance();
  do {
    if (!declareItem(declare.items))
      return false;
  } while (accept(','));
  procedure.body.push_back(std::move(declare));
  return endOfStatement("DECLARE");
}

bool Parser::display(Procedure &procedure) {
  Display display;
  display.loc = token().begin;
  advance();
  if (!expect('(', "after DISPLAY") || !expression(display.message) ||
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
      repeated = put.skip;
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
  put.skip = true;
  if (!accept('('))
    return true;
  return expression(put.lines.emplace()) && expect(')', "after the number of lines");
}

bool Parser::putList(Put &put) {
  if (!expect('(', "after LIST"))
    return false;
  do {
    if (!expression(put.items.emplace_back()))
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
    if (first.kind == Token::Identifier && isAssignment()) {
      if (!assign(procedure))
        skipStatement();
    } else if (keyword && (first.is("DECLARE") || first.is("DCL"))) {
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
