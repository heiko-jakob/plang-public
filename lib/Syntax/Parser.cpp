#include "Syntax/Parser.h"

#include "llvm/ADT/StringSet.h"
#include "llvm/ADT/StringSwitch.h"

using namespace plang;
using namespace plang::syntax;
using llvm::StringRef;

// Statements of PL/I (F) that Plang does not know yet, for better messages.
static bool isLaterStatement(StringRef name) {
  static const llvm::StringSet<> names = {
      "ALLOCATE", "CLOSE",  "DELAY",  "DELETE", "ENTRY", "EXIT", "FORMAT",
      "FREE",     "GET",    "LOCATE", "ON",     "OPEN",  "READ", "REVERT",
      "REWRITE",  "SIGNAL", "UNLOCK", "WAIT",   "WRITE"};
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
      "ENTRY",   "RETURNS", "STATIC", "AUTOMATIC", "BINARY",  "CHARACTER",
      "DECIMAL", "FILE",    "FIXED",  "FLOAT",     "INITIAL", "INTERNAL",
      "OUTPUT",  "PRINT",   "REAL",   "STREAM",    "VARYING"};
  return names.contains(name);
}

// Attributes of PL/I (F) that Plang does not know yet.
static bool isLaterAttribute(StringRef name) {
  static const llvm::StringSet<> names = {
      "ALIGNED",    "AREA",     "BACKWARDS",   "BASED",       "BIT",
      "BUFFERED",   "BUILTIN",  "CELL",        "COMPLEX",     "CONTROLLED",
      "DEFINED",    "DIRECT",   "ENVIRONMENT", "EVENT",       "EXCLUSIVE",
      "EXTERNAL",   "GENERIC",  "INPUT",       "IRREDUCIBLE", "KEYED",
      "LABEL",      "LIKE",     "OFFSET",      "PACKED",      "PICTURE",
      "POINTER",    "POSITION", "RECORD",      "REDUCIBLE",   "SECONDARY",
      "SEQUENTIAL", "SETS",     "TASK",        "TRANSIENT",   "UNALIGNED",
      "UNBUFFERED", "UPDATE",   "USES"};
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
  // The parse functions return false after reporting an error. The rest of the
  // statement is then skipped.
  bool mainHeader(Procedure &procedure);
  bool procedureHeader(Procedure &procedure, bool isMain);
  bool procedureEnd(const Procedure &procedure);
  Statement statement();
  bool statement(Statement &statement);
  void recover(size_t begin);
  Body groupBody(const char *what, Loc loc, const std::vector<Name> &labels);
  bool assign(Statement &statement);
  bool declare(Statement &statement);
  bool declareItem(std::vector<Declare::Item> &items);
  bool attributes(std::vector<Declare::Attribute> &attributes);
  bool attributeTypes(Declare::Attribute &attribute);
  bool display(Statement &statement);
  bool group(Statement &statement);
  bool groupHeader(Group &group);
  bool specification(Group::Specification &specification);
  bool goTo(Statement &statement);
  bool begin(Statement &statement);
  bool call(Statement &statement);
  bool innerProcedure(Statement &statement);
  bool returnStatement(Statement &statement);
  bool ifStatement(Statement &statement);
  bool put(Statement &statement);
  bool putFile(Put &put);
  bool putSkip(Put &put);
  bool putList(Put &put);
  bool expression(Expression &result, int lowest = 1);
  bool factor(Expression &result);
  void string(Expression &result);
  bool repeated(Expression &result);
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
  bool isIf() const;
  bool isEnd() const;
  void skipStatement();

  const std::vector<Token> &tokens;
  Diagnostics &diagnostics;
  size_t pos = 0;
  // The labels of all groups around the current statement, and the name of the
  // procedure. END with one of them closes all groups inside that one too.
  std::vector<std::string> openNames;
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
  if (token().is("IF") && isIf())
    return false;
  return token(ahead).is('=') || token(ahead).is(',');
}

// IF (A) = B THEN ... starts like an assignment to IF(A). It is an IF statement
// if THEN follows directly after a value, because THEN cannot be a name there.
bool Parser::isIf() const {
  for (size_t ahead = 2;
       token(ahead).kind != Token::End && !token(ahead).is(';'); ++ahead) {
    const Token &before = token(ahead - 1);
    if (token(ahead).is("THEN") &&
        (before.is(')') || before.kind != Token::Symbol))
      return true;
  }
  return false;
}

bool Parser::isEnd() const {
  return token().is("END") && !isAssignment() && !token(1).is(':');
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

// 'text' or '101'B
void Parser::string(Expression &result) {
  size_t end = token().end;
  result = operation(Expression::String);
  if (token().is("B") && token().begin == end) {
    result.kind = Expression::Bits;
    advance();
  }
}

// (3)'AB' is the same as 'ABABAB'.
bool Parser::repeated(Expression &result) {
  Loc loc = token().begin;
  advance();
  unsigned count;
  if (StringRef(token().text).getAsInteger(10, count))
    return error("the repetition factor of a string has to be a whole number");
  size_t length = token(2).text.size();
  if (length && count > 32767 / length)
    return error("this string is longer than 32767 characters");
  pos += 2;
  string(result);
  result.loc = loc;
  std::string text;
  for (unsigned i = 0; length && i < count; ++i)
    text += result.text;
  result.text = text;
  return true;
}

bool Parser::factor(Expression &result) {
  const Token &first = token();
  if (first.is('+') || first.is('-') || first.is('^')) {
    result = operation(Expression::Prefix);
    return factor(result.operands.emplace_back());
  }

  if (first.is('(') && token(1).kind == Token::Number && token(2).is(')') &&
      token(3).kind == Token::String) {
    if (!repeated(result))
      return false;
  } else if (first.is('(')) {
    advance();
    if (!expression(result) || !expect(')', "to close the parentheses"))
      return false;
    result.inParentheses = true;
  } else if (first.kind == Token::Number) {
    result = operation(Expression::Number);
  } else if (first.kind == Token::String) {
    string(result);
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

bool Parser::assign(Statement &statement) {
  Assign assign;
  do {
    if (!reference(assign.targets.emplace_back()))
      return false;
  } while (accept(','));
  if (!expect('=', "after the variable") || !expression(assign.value))
    return false;
  if (token().is(','))
    return error("BY NAME is not supported yet");
  statement.content = std::move(assign);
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
    if (name == "ENTRY" || name == "RETURNS") {
      if (!attributeTypes(attribute))
        return false;
    } else if (name == "CHARACTER" && token().is('(') && token(1).is('*')) {
      advance();
      attribute.arguments.push_back(operation(Expression::Asterisk));
      if (!expect(')', "after '*'"))
        return false;
    } else if (!arguments(attribute.arguments)) {
      return false;
    }
  }
  return true;
}

// The parentheses of ENTRY(FIXED, FLOAT) and RETURNS(FIXED). A parameter can be
// left out, as in ENTRY(, FLOAT).
bool Parser::attributeTypes(Declare::Attribute &attribute) {
  if (!accept('('))
    return true;
  attribute.hasTypes = true;
  if (accept(')'))
    return true;
  do {
    if (token().kind == Token::Number)
      return error("structures are not supported yet");
    if (token().is('('))
      return error("arrays are not supported yet");
    if (!attributes(attribute.types.emplace_back()))
      return false;
  } while (accept(','));
  return expect(')', "after the attributes");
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

bool Parser::declare(Statement &statement) {
  Declare declare;
  advance();
  do {
    if (!declareItem(declare.items))
      return false;
  } while (accept(','));
  statement.content = std::move(declare);
  return endOfStatement("DECLARE");
}

bool Parser::display(Statement &statement) {
  Display display;
  advance();
  if (!expect('(', "after DISPLAY") || !expression(display.message) ||
      !expect(')', "after the message"))
    return false;
  if (token().is("REPLY"))
    return error("REPLY is not supported yet");
  statement.content = std::move(display);
  return endOfStatement("DISPLAY");
}

// The options of PUT can come in any order, but only once each.
bool Parser::put(Statement &statement) {
  Put put;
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
  statement.content = std::move(put);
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
  return expression(put.lines.emplace()) &&
         expect(')', "after the number of lines");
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

bool Parser::mainHeader(Procedure &procedure) {
  if (token().kind != Token::Identifier || !token(1).is(':'))
    return error("expected a procedure, such as HELLO: PROCEDURE "
                 "OPTIONS(MAIN);");
  procedure.name = {token().begin, token().text};
  advance();
  advance();
  if (!token().is("PROCEDURE") && !token().is("PROC"))
    return error("expected PROCEDURE");
  return procedureHeader(procedure, /*isMain=*/true);
}

// The options can come in any order. RECURSIVE has no effect: every procedure
// can call itself.
bool Parser::procedureHeader(Procedure &procedure, bool isMain) {
  advance();
  if (token().is('(') && isMain)
    return error("parameters of the main procedure are not supported yet");
  if (accept('(')) {
    do {
      if (token().kind != Token::Identifier)
        return error("expected the name of a parameter");
      procedure.parameters.push_back({token().begin, token().text});
      advance();
    } while (accept(','));
    if (!expect(')', "or ',' after a parameter"))
      return false;
  }
  bool hasMain = false;
  while (true) {
    if (token().is("RECURSIVE")) {
      advance();
    } else if (token().is("RETURNS")) {
      if (procedure.returns)
        return error("RETURNS is given twice");
      procedure.returns = {{token().begin, token().text}, {}, {}};
      advance();
      if (!attributeTypes(*procedure.returns))
        return false;
    } else if (token().is("OPTIONS")) {
      if (!isMain)
        return error("OPTIONS is only possible for the main procedure");
      advance();
      if (!expect('(', "after OPTIONS"))
        return false;
      if (!accept("MAIN"))
        return error("only the option MAIN is supported so far");
      if (!expect(')', "after MAIN"))
        return false;
      hasMain = true;
    } else {
      break;
    }
  }
  if (isMain && !hasMain)
    return error("expected OPTIONS(MAIN): only main procedures are supported "
                 "so far");
  return endOfStatement("PROCEDURE");
}

bool Parser::innerProcedure(Statement &statement) {
  if (statement.labels.empty())
    return error("this procedure needs a name, such as NAME: PROCEDURE;");
  if (statement.labels.size() > 1)
    return error("a procedure with several names is not supported yet");
  Procedure procedure;
  procedure.name = statement.labels[0];
  if (!procedureHeader(procedure, /*isMain=*/false))
    return false;
  procedure.body = groupBody("procedure", statement.loc, statement.labels);
  statement.labels.clear(); // the name is not a label for GO TO
  statement.content = std::move(procedure);
  return true;
}

bool Parser::begin(Statement &statement) {
  advance();
  if (!endOfStatement("BEGIN"))
    return false;
  statement.content =
      Begin{groupBody("block", statement.loc, statement.labels)};
  return true;
}

bool Parser::call(Statement &statement) {
  advance();
  Call call;
  if (!reference(call.procedure))
    return false;
  statement.content = std::move(call);
  return endOfStatement("CALL");
}

bool Parser::returnStatement(Statement &statement) {
  advance();
  Return result;
  if (accept('(') &&
      (!expression(result.value.emplace()) || !expect(')', "after the value")))
    return false;
  statement.content = std::move(result);
  return endOfStatement("RETURN");
}

bool Parser::ifStatement(Statement &statement) {
  If result;
  advance();
  if (!expression(result.condition))
    return false;
  if (!accept("THEN"))
    return error("expected THEN after the condition");
  result.thenBody.push_back(this->statement());
  if (token().is("ELSE") && !isAssignment() && accept("ELSE"))
    result.elseBody.push_back(this->statement());
  statement.content = std::move(result);
  return true;
}

bool Parser::goTo(Statement &statement) {
  if (accept("GO") && !token().is("TO"))
    return error("expected TO after GO");
  advance();
  if (token().kind != Token::Identifier)
    return error("expected a label");
  statement.content = GoTo{{token().begin, token().text}};
  advance();
  if (token().is('('))
    return error("arrays of labels are not supported yet");
  return endOfStatement("GO TO");
}

// TO and BY can come in any order.
bool Parser::specification(Group::Specification &specification) {
  if (!expression(specification.from))
    return false;
  while (token().is("TO") || token().is("BY")) {
    auto &part = token().is("TO") ? specification.to : specification.by;
    if (part)
      return error(token().text + " is given twice");
    advance();
    if (!expression(part.emplace()))
      return false;
  }
  if (!accept("WHILE"))
    return true;
  return expect('(', "after WHILE") &&
         expression(specification.condition.emplace()) &&
         expect(')', "after the condition");
}

bool Parser::groupHeader(Group &group) {
  if (token().is(';'))
    return true;
  if (token().is("WHILE") && token(1).is('(')) {
    advance();
    advance();
    return expression(group.condition.emplace()) &&
           expect(')', "after the condition");
  }
  if (!reference(group.variable.emplace()) ||
      !expect('=', "after the variable of the loop"))
    return false;
  do {
    if (!specification(group.specifications.emplace_back()))
      return false;
  } while (accept(','));
  return true;
}

bool Parser::group(Statement &statement) {
  Group group;
  advance();
  if (!groupHeader(group) || !endOfStatement("DO"))
    return false;
  group.body = groupBody("group", statement.loc, statement.labels);
  statement.content = std::move(group);
  return true;
}

// Reads the statements of a group, block or inner procedure and its END.
Body Parser::groupBody(const char *what, Loc loc,
                       const std::vector<Name> &labels) {
  size_t outer = openNames.size();
  for (const Name &label : labels)
    openNames.push_back(label.text);
  Body body;
  while (!isEnd() && token().kind != Token::End)
    body.push_back(statement());

  auto inner = openNames.begin() + outer;
  bool mine = true;
  if (token().kind == Token::End) {
    if (!diagnostics.hasErrors())
      diagnostics.error(loc, llvm::Twine("this ") + what +
                                 " is not closed with END;");
    mine = false;
  } else if (token(1).kind == Token::Identifier) {
    // An END for a group further out is left for that group.
    auto found = std::find(openNames.begin(), openNames.end(), token(1).text);
    if (found == openNames.end())
      diagnostics.error(token(1).begin, "there is no open group or procedure "
                                        "with the label " +
                                            token(1).text);
    else
      mine = found >= inner;
  }
  openNames.erase(inner, openNames.end());
  if (mine) {
    advance();
    if (token().kind == Token::Identifier)
      advance();
    if (!endOfStatement("END"))
      skipStatement();
  }
  return body;
}

// Skips a statement with an error in it, which began at the given token.
void Parser::recover(size_t begin) {
  skipStatement();
  // If the statement opens a group or a procedure, its END must not be taken
  // for the end of another one.
  for (size_t i = begin; i < pos; ++i) {
    bool starts = i == begin || tokens[i - 1].is(':') ||
                  tokens[i - 1].is("THEN") || tokens[i - 1].is("ELSE");
    if (starts && (tokens[i].is("DO") || tokens[i].is("BEGIN") ||
                   tokens[i].is("PROC") || tokens[i].is("PROCEDURE"))) {
      std::vector<Name> labels;
      if (i > begin + 1 && tokens[i - 1].is(':'))
        labels.push_back({tokens[i - 2].begin, tokens[i - 2].text});
      groupBody("group", tokens[i].begin, labels);
      return;
    }
  }
}

Statement Parser::statement() {
  Statement result;
  size_t begin = pos;
  while (token().kind == Token::Identifier && token(1).is(':')) {
    result.labels.push_back({token().begin, token().text});
    advance();
    advance();
  }
  result.loc = token().begin;
  // END: labels in front of it stand for an empty statement.
  if (isEnd()) {
    if (result.labels.empty())
      error("a statement is missing before this END");
    return result;
  }
  if (!statement(result)) {
    result.content = Empty();
    recover(begin);
  }
  return result;
}

bool Parser::statement(Statement &statement) {
  const Token &first = token();
  if (accept(';'))
    return true;
  if (first.is('%'))
    return error("compile-time statements are not supported yet");
  if (first.kind != Token::Identifier)
    return error("expected a statement");
  if (isAssignment())
    return assign(statement);
  if (first.is("BEGIN"))
    return begin(statement);
  if (first.is("CALL"))
    return call(statement);
  if (first.is("DECLARE") || first.is("DCL"))
    return declare(statement);
  if (first.is("DISPLAY"))
    return display(statement);
  if (first.is("DO"))
    return group(statement);
  if (first.is("GO") || first.is("GOTO"))
    return goTo(statement);
  if (first.is("IF"))
    return ifStatement(statement);
  if (first.is("PUT"))
    return put(statement);
  if (first.is("RETURN"))
    return returnStatement(statement);
  if (first.is("STOP")) {
    advance();
    statement.content = Stop();
    return endOfStatement("STOP");
  }
  if (first.is("ELSE"))
    return error("this ELSE does not follow an IF statement");
  if (token(1).is('(') && token(2).kind == Token::Number && token(3).is(')') &&
      token(4).is(':'))
    return error("arrays of labels are not supported yet");
  if (first.is("PROC") || first.is("PROCEDURE"))
    return innerProcedure(statement);
  if (isLaterStatement(first.text))
    return error("the " + first.text + " statement is not supported yet");
  return error("'" + first.text + "' does not start a statement");
}

bool Parser::procedureEnd(const Procedure &procedure) {
  if (token().kind == Token::End)
    return error("expected END; to close procedure " + procedure.name.text);
  advance();
  if (token().kind == Token::Identifier) {
    if (!token().is(procedure.name.text))
      error("this END names " + token().text + ", but the procedure is " +
            procedure.name.text);
    advance();
  }
  return endOfStatement("END");
}

std::optional<Procedure> Parser::run() {
  Procedure procedure;
  if (!mainHeader(procedure))
    return std::nullopt;
  openNames.push_back(procedure.name.text);
  while (!isEnd() && token().kind != Token::End)
    procedure.body.push_back(statement());
  if (!procedureEnd(procedure))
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
