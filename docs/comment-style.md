# Comment style

This project uses the learncpp comment guideline as its default:

- At the file or library level, describe what the code is for.
- Inside a function, describe how the pieces fit together.
- At the statement level, describe why the code is written this way.

The second rule is a floor, not a target. When the code already says how,
write the reason instead. A comment that repeats the next line is noise.

The project uses no em dashes, no en dashes, and no double hyphen used as a
dash. Use a period, comma, colon, or parentheses. Keep hyphens in compound
words, code, paths, and URLs.

## What good comments do here

- Explain a decision that is not obvious from the code.
- Record a constraint, unit, ownership rule, or failure mode.
- Warn about a bug that was fixed, especially when the obvious cleanup would
  bring it back.
- Name the caller or callee when the relationship matters.
- Point to the canonical document when the history is too long for a comment.

Good examples in this tree:

- `AnimateFish.cpp`: the float-first range check exists because the old integer
  square overflowed at high view distance.
- `Ship.cpp`: the `WCircles` guard exists because the spawn rate can outrun the
  ripple lifetime and overwrite the globals after the array.
- `LoadValidate.h`: each helper says what it rejects and which loader bug it
  prevents.
- `GLModel.cpp`: the viewmodel depth range explains why clearing depth was
  wrong, not just what the new range is.

## What to avoid

- Restating a line: `// Check version`, `// Draw menus`, `// Reset the states`.
  Remove these unless the section marker genuinely helps navigation.
- Commented-out code. Git already keeps it. Delete the code. If a removed
  branch encoded a policy or a flag, leave one short prose note that names the
  flag and the old behavior. Do not keep whole blocks.
- Historical narration that reads like a changelog. Keep the invariant and link
  the design note.
- Marketing words: seamless, robust, comprehensive, leverage, crucial. Say what
  the code actually does.
- A comment on every function. Small, well-named functions do not need one.
- Stale file and line references. Name the function or file, not a line number.

## Function comments

Use a short contract comment for functions that are public, large, or easy to
call incorrectly. Cover the inputs, the output, and the failure path. Skip it
for getters and obvious helpers.

```cpp
// Returns false when the file is truncated or a count exceeds the destination
// array. The caller is expected to halt the load; this helper never calls
// DoHalt because the tests drive it directly.
bool ReadAnimationHeader(...);
```

## Statement comments

Write the reason, not the action.

```cpp
// Bad: the comment says what the next line already says.
count++;

// Good: the comment says why the order matters.
// Increment before the early return so the retry budget covers this attempt.
count++;
```

## Before and after

```cpp
// Before
// Load the config. This runs once at startup. Then apply defaults.

// After
// Load the config once at startup, then fill in defaults for keys the file
// does not mention.
```

```cpp
// Before
// Reset the cache.

// After
// Do not reset the cache here. The renderer owns it and clears it at the end
// of the frame.
```

## Review checklist

- Does the comment explain something the code cannot?
- Would a new maintainer know why the code is shaped this way?
- Is there a dash that should be a period, comma, colon, or parentheses?
- Is any commented-out code still present?
- Does the comment still match the current function and file names?
- Can the comment be shorter without losing the reason?
