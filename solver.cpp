#include <cctype>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

struct Expr;

struct And {
  std::shared_ptr<Expr> left, right;
};

struct Or {
  std::shared_ptr<Expr> left, right;
};

struct Neg {
  std::shared_ptr<Expr> expr;
};

struct Impl {
  std::shared_ptr<Expr> left, right;
};

struct Lit {
  std::string name;
};

struct Expr {
  using ExprVariant = std::variant<And, Or, Neg, Impl, Lit>;
  ExprVariant value;
};

using Context = std::unordered_map<std::string, bool>;

inline std::shared_ptr<Expr> make_and(std::shared_ptr<Expr> l,
                                      std::shared_ptr<Expr> r) {
  return std::make_shared<Expr>(Expr{And{l, r}});
}

inline std::shared_ptr<Expr> make_or(std::shared_ptr<Expr> l,
                                     std::shared_ptr<Expr> r) {
  return std::make_shared<Expr>(Expr{Or{l, r}});
}

inline std::shared_ptr<Expr> make_neg(std::shared_ptr<Expr> e) {
  return std::make_shared<Expr>(Expr{Neg{e}});
}

inline std::shared_ptr<Expr> make_impl(std::shared_ptr<Expr> l,
                                       std::shared_ptr<Expr> r) {
  return std::make_shared<Expr>(Expr{Impl{l, r}});
}

inline std::shared_ptr<Expr> make_lit(const std::string &name) {
  return std::make_shared<Expr>(Expr{Lit{name}});
}

struct ParserError : std::runtime_error {
  size_t pos, line;
  ParserError(size_t pos, size_t line, std::string what)
      : std::runtime_error(what), pos(pos), line(line) {}
};

struct Define {
  std::string ident;
  std::shared_ptr<Expr> value;
};

using Statement = std::variant<Define, Expr>;

struct Parser {
  std::string input;
  size_t cursor{0}, line_pos{0}, line{0};

  Parser(std::string input) : input(input) {}

  bool has_prefix(std::string val) {
    skip_ws();
    if (cursor + val.size() > input.size())
      return false;
    return input.substr(cursor, val.size()) == val;
  }

  bool match(const std::string &val) {
    if (has_prefix(val)) {
      cursor += val.size();
      return true;
    }
    return false;
  }

  void expect(std::string val) {
    if (!has_prefix(val))
      throw ParserError(cursor - line_pos, line, "Expected '" + val + "'");
    cursor += val.size();
  }

  bool eof() { return cursor >= input.size(); }

  void skip_ws() {
    while (!eof() && isspace(input[cursor])) {
      if (input[cursor] == '\n') {
        ++line;
        line_pos = cursor + 1;
      }
      ++cursor;
    }
  }

  std::shared_ptr<Statement> parse_stmt() {
    if (match(";")) {
      while (!eof() && input[cursor] != '\n')
        ++cursor;
      return parse_stmt();
    }
    if (match("let")) {
      auto ident = parse_identifier();
      expect("=");
      auto expr = parse_expr();
      expect(";");
      return std::make_shared<Statement>(Define{ident, expr});
    } else {
      auto expr = parse_expr();
      expect(";");
      return std::make_shared<Statement>(*expr);
    }
  }

  std::shared_ptr<Expr> parse_expr() { return parse_impl(); }

  std::string parse_identifier() {
    skip_ws();
    size_t start = cursor;
    while (!eof() && (isalnum(input[cursor]) || input[cursor] == '_'))
      ++cursor;
    if (start == cursor)
      throw ParserError(cursor - line_pos, line, "Expected identifier");
    return input.substr(start, cursor - start);
  }

  std::shared_ptr<Expr> parse_impl() {
    skip_ws();
    auto left = parse_or();
    while (match("=>")) {
      auto right = parse_impl();
      left = make_impl(left, right);
    }
    return left;
  }

  std::shared_ptr<Expr> parse_or() {
    skip_ws();
    auto left = parse_and();
    while (match("|")) {
      auto right = parse_and();
      left = make_or(left, right);
    }
    return left;
  }

  std::shared_ptr<Expr> parse_and() {
    skip_ws();
    auto left = parse_not();
    while (match("&")) {
      auto right = parse_not();
      left = make_and(left, right);
    }
    return left;
  }

  std::shared_ptr<Expr> parse_not() {
    skip_ws();
    if (match("~")) {
      return make_neg(parse_not());
    }
    return parse_primary();
  }

  std::shared_ptr<Expr> parse_primary() {
    skip_ws();
    if (match("(")) {
      auto e = parse_expr();
      skip_ws();
      expect(")");
      return e;
    }
    return make_lit(parse_identifier());
  }
};

void print_expr(const std::shared_ptr<Expr> &expr) {
  if (!expr)
    return;

  std::visit(
      [&](auto &&node) {
        using T = std::decay_t<decltype(node)>;
        if constexpr (std::is_same_v<T, Lit>) {
          std::cout << node.name;
        } else if constexpr (std::is_same_v<T, Neg>) {
          std::cout << "~";
          bool needs_parens = std::holds_alternative<And>(node.expr->value) ||
                              std::holds_alternative<Or>(node.expr->value);
          if (needs_parens)
            std::cout << "(";
          print_expr(node.expr);
          if (needs_parens)
            std::cout << ")";
        } else if constexpr (std::is_same_v<T, And>) {
          std::cout << "(";
          print_expr(node.left);
          std::cout << " & ";
          print_expr(node.right);
          std::cout << ")";
        } else if constexpr (std::is_same_v<T, Or>) {
          std::cout << "(";
          print_expr(node.left);
          std::cout << " | ";
          print_expr(node.right);
          std::cout << ")";
        } else if constexpr (std::is_same_v<T, Impl>) {
          std::cout << "(";
          print_expr(node.left);
          std::cout << " => ";
          print_expr(node.right);
          std::cout << ")";
        }
      },
      expr->value);
}

bool evaluate(const Expr &ex, Context &context) {
  return std::visit(
      [&](auto &&arg) -> bool {
        using T = std::decay_t<decltype(arg)>;

        if constexpr (std::is_same_v<T, And>) {
          return evaluate(*arg.left, context) && evaluate(*arg.right, context);
        } else if constexpr (std::is_same_v<T, Or>) {
          return evaluate(*arg.left, context) || evaluate(*arg.right, context);
        } else if constexpr (std::is_same_v<T, Impl>) {
          return !evaluate(*arg.left, context) || evaluate(*arg.right, context);
        } else if constexpr (std::is_same_v<T, Neg>) {
          return !evaluate(*arg.expr, context);
        } else if constexpr (std::is_same_v<T, Lit>) {
          auto it = context.find(arg.name);
          if (it == context.end()) {
            throw std::runtime_error("Variable not found in declaration '" +
                                     arg.name + "'");
          }
          return it->second;
        }
        throw std::runtime_error("Unreachable");
      },
      ex.value);
}

void find_free(Expr &ex, std::unordered_set<std::string> &vars, Context &ctx) {
  std::visit(
      [&](auto &&arg) {
        using T = std::decay_t<decltype(arg)>;

        if constexpr (std::is_same_v<T, And> || std::is_same_v<T, Or> ||
                      std::is_same_v<T, Impl>) {
          find_free(*arg.left, vars, ctx);
          find_free(*arg.right, vars, ctx);
        } else if constexpr (std::is_same_v<T, Neg>) {
          find_free(*arg.expr, vars, ctx);
        } else if constexpr (std::is_same_v<T, Lit>) {
          if (ctx.find(arg.name) == ctx.end()) {
            vars.insert(arg.name);
          }
        }
      },
      ex.value);
}

bool equals(const std::shared_ptr<Expr> &a, const std::shared_ptr<Expr> &b);

bool equals_expr(const Expr &a, const Expr &b) {
  if (a.value.index() != b.value.index())
    return false;

  return std::visit(
      [&](auto &&argA) -> bool {
        using T = std::decay_t<decltype(argA)>;
        auto argB = std::get<T>(b.value);

        if constexpr (std::is_same_v<T, Lit>) {
          return argA.name == argB.name;
        } else if constexpr (std::is_same_v<T, Neg>) {
          return equals(argA.expr, argB.expr);
        } else if constexpr (std::is_same_v<T, And> || std::is_same_v<T, Or> ||
                             std::is_same_v<T, Impl>) {
          return equals(argA.left, argB.left) && equals(argA.right, argB.right);
        }
      },
      a.value);
}

bool equals(const std::shared_ptr<Expr> &a, const std::shared_ptr<Expr> &b) {
  if (a.get() == b.get())
    return true;
  if (!a || !b)
    return false;
  return equals_expr(*a, *b);
}

std::shared_ptr<Expr> rewrite(const std::shared_ptr<Expr> &ex) {
  return std::visit(
      [&](auto &&arg) -> std::shared_ptr<Expr> {
        using T = std::decay_t<decltype(arg)>;

        if constexpr (std::is_same_v<T, Or>) {
          if (std::holds_alternative<And>(arg.left->value)) {
            auto x = std::get<And>(arg.left->value);
            return make_and(rewrite(make_or(x.left, arg.right)),
                            rewrite(make_or(x.right, arg.right)));
          }
          if (std::holds_alternative<And>(arg.right->value)) {
            auto x = std::get<And>(arg.right->value);
            return make_and(rewrite(make_or(arg.left, x.left)),
                            rewrite(make_or(arg.left, x.right)));
          }
          return make_or(rewrite(arg.left), rewrite(arg.right));

        } else if constexpr (std::is_same_v<T, And>) {
          return make_and(rewrite(arg.left), rewrite(arg.right));

        } else if constexpr (std::is_same_v<T, Impl>) {
          return rewrite(make_or(make_neg(arg.left), arg.right));

        } else if constexpr (std::is_same_v<T, Neg>) {
          if (std::holds_alternative<Neg>(arg.expr->value)) {
            return rewrite(std::get<Neg>(arg.expr->value).expr);
          } else if (std::holds_alternative<And>(arg.expr->value)) {
            auto x = std::get<And>(arg.expr->value);
            return rewrite(make_or(make_neg(x.left), make_neg(x.right)));
          } else if (std::holds_alternative<Or>(arg.expr->value)) {
            auto x = std::get<Or>(arg.expr->value);
            return rewrite(make_and(make_neg(x.left), make_neg(x.right)));
          } else {
            return make_neg(rewrite(arg.expr));
          }

        } else if constexpr (std::is_same_v<T, Lit>) {
          return make_lit(arg.name);
        }
      },
      ex->value);
}
std::shared_ptr<Expr> rewrite_full(std::shared_ptr<Expr> &ex) {
  while (true) {
    auto rewritten = rewrite(ex);
    if (equals(rewritten, ex))
      break;
    ex = rewritten;
  }
  return ex;
}

bool eval_literal(const std::shared_ptr<Expr> &lit, const Context &ctx) {
  if (std::holds_alternative<Lit>(lit->value)) {
    auto name = std::get<Lit>(lit->value).name;
    auto it = ctx.find(name);
    return (it != ctx.end()) && it->second;
  }
  if (std::holds_alternative<Neg>(lit->value)) {
    auto inner = std::get<Neg>(lit->value).expr;
    auto name = std::get<Lit>(inner->value).name;
    auto it = ctx.find(name);
    return (it != ctx.end()) && !it->second;
  }
  throw std::runtime_error("Not a literal");
}

inline bool is_lit(const std::shared_ptr<Expr> &e) {
  return std::holds_alternative<Lit>(e->value) ||
         (std::holds_alternative<Neg>(e->value) &&
          std::holds_alternative<Lit>(std::get<Neg>(e->value).expr->value));
}

inline std::string lit_var(const std::shared_ptr<Expr> &e) {
  if (std::holds_alternative<Lit>(e->value))
    return std::get<Lit>(e->value).name;
  if (std::holds_alternative<Neg>(e->value)) {
    auto inner = std::get<Neg>(e->value).expr;
    if (!std::holds_alternative<Lit>(inner->value))
      throw std::runtime_error("Neg does not wrap a Lit");
    return std::get<Lit>(inner->value).name;
  }
  throw std::runtime_error("lit_var called on non-literal");
}

inline bool lit_is_positive(const std::shared_ptr<Expr> &e) {
  return std::holds_alternative<Lit>(e->value);
}

inline std::optional<bool> eval_lit(const std::shared_ptr<Expr> &e,
                                    const Context &ctx) {
  auto name = lit_var(e);
  auto it = ctx.find(name);
  if (it == ctx.end())
    return std::nullopt;
  bool var_val = it->second;
  return lit_is_positive(e) ? std::optional<bool>(var_val)
                            : std::optional<bool>(!var_val);
}

void gather_clause_literals(const std::shared_ptr<Expr> &clause,
                            std::vector<std::shared_ptr<Expr>> &out) {
  if (std::holds_alternative<Or>(clause->value)) {
    auto o = std::get<Or>(clause->value);
    gather_clause_literals(o.left, out);
    gather_clause_literals(o.right, out);
  } else if (is_lit(clause)) {
    out.push_back(clause);
  } else {
    throw std::runtime_error("Non-literal inside OR-clause");
  }
}

template <class F>
void for_each_clause(const std::shared_ptr<Expr> &ex, F &&fn) {
  if (std::holds_alternative<And>(ex->value)) {
    auto a = std::get<And>(ex->value);
    for_each_clause(a.left, fn);
    for_each_clause(a.right, fn);
  } else {
    fn(ex);
  }
}

void analyze_formula(const std::shared_ptr<Expr> &ex, const Context &ctx,
                     bool &any_empty_clause, bool &all_satisfied,
                     std::shared_ptr<Expr> &unit_lit) {
  any_empty_clause = false;
  all_satisfied = true;
  unit_lit.reset();

  for_each_clause(ex, [&](const std::shared_ptr<Expr> &clause_node) {
    std::vector<std::shared_ptr<Expr>> lits;
    gather_clause_literals(clause_node, lits);

    bool clause_true = false;
    int unassigned_count = 0;
    std::shared_ptr<Expr> last_unassigned;

    for (auto &L : lits) {
      auto v = eval_lit(L, ctx);
      if (v && *v) {
        clause_true = true;
        break;
      }
      if (!v) {
        unassigned_count++;
        last_unassigned = L;
      }
    }

    if (clause_true) {
    } else if (unassigned_count == 0) {
      any_empty_clause = true;
    } else {
      all_satisfied = false;
      if (!unit_lit && unassigned_count == 1)
        unit_lit = last_unassigned;
    }
  });
}

bool pick_pure_literal(const std::shared_ptr<Expr> &ex, const Context &ctx,
                       std::string &var, bool &value) {
  std::unordered_map<std::string, int> pol;
  bool saw_any = false;

  for_each_clause(ex, [&](const std::shared_ptr<Expr> &clause_node) {
    std::vector<std::shared_ptr<Expr>> lits;
    gather_clause_literals(clause_node, lits);

    bool clause_true = false;
    for (auto &L : lits) {
      auto v = eval_lit(L, ctx);
      if (v && *v) {
        clause_true = true;
        break;
      }
    }
    if (clause_true)
      return;

    for (auto &L : lits) {
      auto v = eval_lit(L, ctx);
      if (v.has_value())
        continue;
      saw_any = true;
      auto name = lit_var(L);
      pol[name] += (lit_is_positive(L) ? 1 : -1);
    }
  });

  if (!saw_any)
    return false;

  for (auto &[name, p] : pol) {
    if (p > 0) {
      var = name;
      value = true;
      return true;
    }
    if (p < 0) {
      var = name;
      value = false;
      return true;
    }
  }
  return false;
}

bool choose_branch_var(const std::shared_ptr<Expr> &ex, const Context &ctx,
                       std::string &var) {
  bool found = false;
  for_each_clause(ex, [&](const std::shared_ptr<Expr> &clause_node) {
    if (found)
      return;
    std::vector<std::shared_ptr<Expr>> lits;
    gather_clause_literals(clause_node, lits);
    for (auto &L : lits) {
      auto name = lit_var(L);
      if (!ctx.count(name)) {
        var = name;
        found = true;
        break;
      }
    }
  });
  return found;
}

bool solve(const std::shared_ptr<Expr> &ex, Context &ctx) {
  bool any_empty = false, all_sat = false;
  std::shared_ptr<Expr> unit;
  analyze_formula(ex, ctx, any_empty, all_sat, unit);

  if (any_empty)
    return false;
  if (all_sat)
    return true;

  if (unit) {
    auto name = lit_var(unit);
    bool val = lit_is_positive(unit);
    auto it = ctx.find(name);
    if (it != ctx.end()) {
      if (it->second != val)
        return false;
      return solve(ex, ctx);
    }
    Context ctx2 = ctx;
    ctx2[name] = val;
    return solve(ex, ctx2) ? (ctx = std::move(ctx2), true) : false;
  }

  std::string pvar;
  bool pval = false;
  if (pick_pure_literal(ex, ctx, pvar, pval)) {
    Context ctx2 = ctx;
    ctx2[pvar] = pval;
    return solve(ex, ctx2) ? (ctx = std::move(ctx2), true) : false;
  }

  std::string var;
  if (!choose_branch_var(ex, ctx, var)) {
    return true;
  }

  {
    Context ctx2 = ctx;
    ctx2[var] = true;
    if (solve(ex, ctx2)) {
      ctx = std::move(ctx2);
      return true;
    }
  }
  {
    Context ctx2 = ctx;
    ctx2[var] = false;
    if (solve(ex, ctx2)) {
      ctx = std::move(ctx2);
      return true;
    }
  }
  return false;
}

int main(int argc, char *argv[]) {
  if (argc < 2) {
    std::cout << "Expected filename";
    return 1;
  }

  std::string file = [&]() -> std::string {
    std::ifstream fs(argv[1]);
    std::stringstream ss;
    ss << fs.rdbuf();
    return ss.str();
  }();

  std::vector<std::shared_ptr<Statement>> stmts{};

  try {
    Parser p{file};
    while (!p.eof()) {
      stmts.emplace_back(p.parse_stmt());
      p.skip_ws();
    }
  } catch (const ParserError &e) {
    std::stringstream ss(file);
    std::string s;
    s.reserve(512);
    for (size_t i = 0; i < e.line; ++i) {
      std::getline(ss, s);
    }
    std::getline(ss, s);
    std::cout << s << "\n";
    std::cout << e.pos;
    for (size_t i = 0; i < e.pos; ++i) {
      std::cout << " ";
    }
    std::cout << "^\n";
    std::cout << "ParserError: " << e.what() << "\n";
    return 1;
  }

  Context ctx{{"true", true}, {"false", false}};
  std::shared_ptr<Expr> tree = nullptr;
  for (auto &stmt : stmts) {
    std::visit(
        [&](auto &&arg) {
          using T = std::decay_t<decltype(arg)>;
          if constexpr (std::is_same_v<T, Define>) {
            if (ctx.find(arg.ident) != ctx.end()) {
              std::cout << "WARNING: Setting existing constraint '" << arg.ident
                        << "'\n";
            }
            std::cout << "let " << arg.ident << " = ";
            print_expr(arg.value);
            std::cout << "\n";
            ctx[arg.ident] = evaluate(*arg.value, ctx);
          } else if constexpr (std::is_same_v<T, Expr>) {
            print_expr(std::make_shared<Expr>(arg));
            std::cout << "\n";
            if (tree == nullptr) {
              tree = std::make_shared<Expr>(arg);
            } else {
              tree = make_and(tree, std::make_shared<Expr>(arg));
            }
          }
        },
        *stmt);
  }
  tree = rewrite_full(tree);
  print_expr(tree);
  std::cout << "\n";
  bool s = solve(tree, ctx);
  if (!s) {
    std::cout << "Not solvable." << std::endl;
    return 1;
  }
  std::cout << "Found match: " << "\n";
  for (auto &[k, v] : ctx) {
    if (k == "true" || k == "false")
      continue;
    std::cout << k << " = " << (v ? "true" : "false") << "\n";
  }
  std::unordered_set<std::string> frees{};
  std::cout << "\n";
  find_free(*tree, frees, ctx);
  for (auto &free : frees) {
    std::cout << "Unconstrained: " << free << "\n";
  }
}