#pragma once

/// The standard widget library. Every widget is a free function built on Context's public
/// API (allocate → interact → draw), so application widgets are written the same way.
///
/// Labels: widgets with a value (slider, input, combo, ...) draw their label in a left-hand
/// column (Style::labelRatio) and the control on the right. Use "##id" for no visible label.
/// Functions returning bool report a change (or a click) this frame.
///
/// One header per category in loom/widgets/; this header includes them all.

#include "loom/widgets/Text.hpp"
#include "loom/widgets/Buttons.hpp"
#include "loom/widgets/Values.hpp"
#include "loom/widgets/InputText.hpp"
#include "loom/widgets/Choices.hpp"
#include "loom/widgets/Structure.hpp"
#include "loom/widgets/Media.hpp"
#include "loom/widgets/Menus.hpp"
#include "loom/widgets/AppLayout.hpp"
#include "loom/widgets/Tables.hpp"
#include "loom/widgets/Lists.hpp"
