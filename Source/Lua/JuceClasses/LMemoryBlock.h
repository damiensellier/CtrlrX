#ifndef __L_MEMORY_BLOCK__
#define __L_MEMORY_BLOCK__

#include "luabind/object_fwd.hpp"

class LMemoryBlock : public MemoryBlock
{
	public:
		LMemoryBlock()
		{}
		LMemoryBlock(const size_t size,bool zero) : MemoryBlock(size,zero)
		{}
		LMemoryBlock(const MemoryBlock &other) : MemoryBlock(other)
		{}
		LMemoryBlock(const int initSize) : MemoryBlock((size_t)initSize, true)
		{}
		LMemoryBlock (const void *dataToInitialiseFrom, size_t sizeInBytes);
		LMemoryBlock(const String &hexData);
		LMemoryBlock(luabind::object const& table);
		void init(int size); // Added v5.6.35. Thanks to @dnaldoog
		char operator[] (const int offset) const noexcept;
		void insertIntoTable(luabind::object const& table);
		void createFromTable(luabind::object const &table);
		uint8 getByte(const int position) const;
		LMemoryBlock getRange(const int startingPosition, const int numBytes) const;
		String toHexString(const int groupSize);
		void insert (MemoryBlock &dataToInsert, int insertPosition);
		void insert (MemoryBlock &dataToInsert, int dataSize, int insertPosition);
		void append (MemoryBlock &dataToAppend);
		void copyFrom(MemoryBlock &dataToCopy, int destinationOffset, int numBytes);
		void copyTo(MemoryBlock &dataToCopy, int sourceOffset, int numBytes);
		void replaceWith(MemoryBlock &dataToReplace);
		int getBitRange (int bitRangeStart, int numBits);
		void setBitRange(int bitRangeStart, int numBits, int binaryNumberToApply);
		void removeSection(const int startByte, const int dataSize);
		void setByte (const int bytePosition, const uint8 byteValue);
		double getSize() const noexcept;
		void toLuaTable (luabind::object tableToWriteTo);
		static LMemoryBlock fromLuaTable (luabind::object const& table);
		// static LMemoryBlock createWithSize(int size); // Added v5.6.35. Thanks to @dnaldoog // Removed v8.0.100: declared only, never defined or bound to Lua
		static void wrapForLua (lua_State *L);
		LMemoryBlock compressZlib();
		LMemoryBlock decompressZlib();
		LMemoryBlock compressGzip();
		LMemoryBlock decompressGzip();
		luabind::object toBinaryString(lua_State* L) const;
		static LMemoryBlock fromLuaString(const juce::String& data);
		static LMemoryBlock fromLuaString(luabind::object const& self, const juce::String& strData);
		static LMemoryBlock fromLuaBinaryString(luabind::object const& luaString);
		static LMemoryBlock fromLuaStringToAscii(const juce::String& strData);
		uintptr_t getRawAddress() const noexcept { // Added v5.6.36. LuaJit addon
			return reinterpret_cast<uintptr_t>(MemoryBlock::getData());
		}
};

#endif
