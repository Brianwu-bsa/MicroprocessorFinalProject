# Notes for Claude (SEH500 final project)

- **Only the school GitHub account `Brianwu-bsa` may commit and push to this repo.** The repo's local git config sets the commit identity to that account (`user.name "Brianwu-bsa"`, `user.email "219165736+Brianwu-bsa@users.noreply.github.com"`). Brian's other GitHub account is personal and has no push access, so if a push asks for a sign-in, it must be the school account. Never commit under another identity, and don't change the repo's local `user.*` config.
- **No AI attribution in commits:** no `Co-Authored-By: Claude` trailer and no "Generated with Claude Code" line. AI use is declared in file headers and the report instead.
- The README's top table lists the parts Brian and Shub write themselves (`nn.s`, `led.s`, `pit_handler.s`). Don't write those unless asked. Everything else is written with AI, and each AI-written file says so in its header comment.
- **`nn.s`: the instructions and inline comments are Brian's.** The header blocks (file header, memory map, function headers with register tables) are Claude's, and its GenAI line says so, plus that Claude fixed typos in his comments. Don't reword his inline comments.
- **In Shub's files** (`led.s`, `pit_handler.s`) the GenAI line is short: the header (and in `pit_handler.s` the `dsb` line) came from Claude, the instructions are his.
