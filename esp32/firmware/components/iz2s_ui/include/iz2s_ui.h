// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

/* Start the board's display/keyboard task. The UI only requests installation
 * and reads snapshots through the installer's public interface. */
void iz2s_ui_start(void);
