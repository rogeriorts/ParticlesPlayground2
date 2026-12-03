# Last documented commit

c62169635b0a817f50532b14ebbb816234df590d

`docs/user_manual.md`, `docs/developer_guide.md` and the pictures in
`docs/images/` describe the code as of this commit, except where a
`TODO (docs)` note says what is missing.

**How it works.**

- **Each change** does not rewrite the docs or retake the screenshots. It adds
  a `TODO (docs)` note in `docs/user_manual.md` and/or
  `docs/developer_guide.md`, where the text no longer matches, saying what is
  missing or wrong:

  > **TODO (docs):** what changed and what to fix here.

  Its commit message also describes the change in detail (behavior, json keys
  with defaults and limits, window, files, design decisions and why).
- **A documentation task** finds the notes (`TODO (docs)`) and reads
  `git log <commit above>..HEAD`, updates the manual, the guide and the
  screenshots, removes the notes it resolved, and replaces the commit above
  with the last commit it documented.
