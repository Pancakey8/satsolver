# SAT Solver

SAT Solver implemented in C++. Based on DPLL algorithm.

## Usage

Solver takes a filepath as argument. The file should contain a list of
constraints.

Syntax:

- Each "line" consists of a statement, which is followed by a semicolon.
- A line may start with a semicolon, in which case it is ignored (Comment).
- A statement may be a `let` statement. This forces a value on a literal as a
  constraint (Example: `let lit = true;`).
- A statement may be an expression. Expression statements are each considered
  constraints. They're all evaluated together. This means `a; b;` and `a & b;`
  are equivalent.

Example usage can be found in `test`.

## Explanations

Given statements are joined into a single formula. Simplifications are applied
(distribution, double negation, de morgan) to get the conjunctive normal form
(CNF). This allows for DPLL to be applied. The implementation here is
inefficient, but I'm going off of the core principle of "If it works, don't
touch it".
