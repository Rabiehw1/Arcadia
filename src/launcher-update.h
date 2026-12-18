// SPDX-License-Identifier: GPL-2.0-or-later
// Replacing Arcadia's own files during a self-update as a recoverable
// transaction. A journal (.arcadia-update.json beside arcadia.exe) records
// each file as it is replaced, its previous copy kept in the stage folder.
// The new Arcadia confirms that it started; until it does, the update can be
// reversed, by the updating process if the new version fails to start, or
// by the next start of Arcadia if the update was interrupted.
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace launcher_update
{
namespace fs = std::filesystem;

fs::path journalPath(const fs::path& root);

// Moves each of files (relative paths) from stage/payload into root, the
// current copy going to stage/previous. On failure the files already
// replaced are put back and false is returned.
bool apply(const fs::path& root, const fs::path& stage, const std::vector<fs::path>& files,
		std::string& error);
// The new version has been started and is expected to confirm.
bool markLaunched(const fs::path& root);
// Called by the new version once it is up; true if there was an update.
bool confirm(const fs::path& root);
bool confirmed(const fs::path& root);
// Puts every replaced file back from the journal.
bool rollback(const fs::path& root, std::string& error);
// Removes the journal and the stage folder (best effort for files in use).
void finish(const fs::path& root);

enum class Recovery { None, Finished, RolledBack, Failed };
// At start-up, when no update is running: completes a confirmed update or
// reverses an unconfirmed one. relaunch is set when arcadia.exe itself was
// put back, so the running (rejected) program should start it and exit.
Recovery recover(const fs::path& root, bool& relaunch, std::string& error);
// Removes stage folders no journal refers to.
void removeStaleStages(const fs::path& root);
}
