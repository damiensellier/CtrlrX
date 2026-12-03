#include "stdafx.h"
#include "stdafx_luabind.h"
#include "LColourSelector.h"

void LColourSelector::wrapForLua (lua_State *L)
{
	using namespace luabind;

	// setCurrentColour sends the change message, as JUCE's default argument does: Lua has no
	// NotificationType values. addChangeListener is not bound: Lua can't make a ChangeListener.
	module(L)
	[
		class_<ColourSelector, bases<Component> >("ColourSelector")
			.def(constructor<>())
			.def(constructor<int>())
			.def(constructor<int, int>())
			.def(constructor<int, int, int>())
			.def("getCurrentColour", &ColourSelector::getCurrentColour)
			.def("setCurrentColour", +[](ColourSelector &selector, const Colour &colour) { selector.setCurrentColour (colour); })
			.def("getNumSwatches", &ColourSelector::getNumSwatches)
			.def("getSwatchColour", &ColourSelector::getSwatchColour)
			.def("setSwatchColour", &ColourSelector::setSwatchColour)
			.enum_("ColourSelectorOptions")
			[
				value("showAlphaChannel", ColourSelector::showAlphaChannel),
				value("showColourAtTop", ColourSelector::showColourAtTop),
				value("showSliders", ColourSelector::showSliders),
				value("showColourspace", ColourSelector::showColourspace),
				value("editableColour", ColourSelector::editableColour)
			]
	];
}
