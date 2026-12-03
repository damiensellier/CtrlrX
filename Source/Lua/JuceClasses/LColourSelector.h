#ifndef L_COLOUR_SELECTOR
#define L_COLOUR_SELECTOR

#include "JuceHeader.h"
extern "C"
{
	#include "lua.h"
}

// JUCE's ColourSelector as a Lua component class. From John Goodland's v8.0.87 (d3d0590c4).
class LColourSelector
{
	public:
		static void wrapForLua (lua_State *L);
};

#endif
