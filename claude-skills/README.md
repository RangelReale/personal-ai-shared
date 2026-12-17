# Claude skill backups

Backup copies of local Claude Code skills, one folder per skill. Claude Code does not load skills
from this folder; a skill works only after it is installed on a machine.

| Skill | What it does | Needs |
|---|---|---|
| [`install-ipa`](install-ipa/SKILL.md) | signs the `.ipa` of a GitHub release and installs it on a connected iPhone or iPad | macOS, Xcode, `gh`, Python 3.8 or newer |
| [`start-all-milestones`](start-all-milestones/SKILL.md) | coordinates subagents through every milestone of a plan that does not need the user | the `Agent` tool; `watch-github-ci` and `personal-rules:mmp` if installed |
| [`start-next-milestone`](start-next-milestone/SKILL.md) | coordinates subagents through the next milestone (or the next few) of a plan | the `Agent` tool; `watch-github-ci` and `personal-rules:mmp` if installed |

In the commands below, `<config>` is the Claude Code configuration folder: `$CLAUDE_CONFIG_DIR`
if it is set, otherwise `~/.claude`.

## Install a skill

1. If `<config>/skills/<skill>` exists, compare it with the backup and ask before replacing it.
2. Copy the folder: `mkdir -p <config>/skills && cp -Rp claude-skills/<skill> <config>/skills/`.
3. Check that the skill appears in a new Claude Code session.

## Back up a skill

1. Read every file first. This repository is public: leave out secrets, personal data and
   anything that describes one machine.
2. Copy the skill's folder here, without generated files such as `__pycache__/`.
3. In `SKILL.md`, write paths to the skill's own files as `${CLAUDE_SKILL_DIR}/<file>`. Claude Code
   replaces it with the installed folder, so the skill works in any configuration folder.
4. Add or update the skill's row in the table above.
