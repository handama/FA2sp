#include "TestCommon.h"
#include "ExtraWindow/CLuaConsole/LuaBrush.h"

TEST(LuaBrushTest, DeclarationMustBeOnFirstLine)
{
    EXPECT_TRUE(LuaBrush::IsBrushScript("lua_brush()\nprint(X, Y)"));
    EXPECT_TRUE(LuaBrush::IsBrushScript("\t lua_brush ( ) ; -- paint\r\nprint(X)"));
    EXPECT_FALSE(LuaBrush::IsBrushScript("\nlua_brush()"));
    EXPECT_FALSE(LuaBrush::IsBrushScript("-- intro\nlua_brush()"));
    EXPECT_FALSE(LuaBrush::IsBrushScript("lua_brush(1)"));
    EXPECT_FALSE(LuaBrush::IsBrushScript("print('lua_brush()')"));
}

TEST(LuaBrushTest, RecognizesLegacyCallsAnywhereInCode)
{
    EXPECT_TRUE(LuaBrush::IsBrushScript("if running_lua_brush() then print(X, Y) end"));
    EXPECT_TRUE(LuaBrush::IsBrushScript("local function f()\n return running_lua_brush -- test\n ( )\nend"));
    EXPECT_TRUE(LuaBrush::IsBrushScript("--[[ intro ]]\nlocal ok = running_lua_brush --[=[why]=] ()"));
    EXPECT_TRUE(LuaBrush::IsBrushScript("print('normal')\nif not running_lua_brush() then return end"));
}

TEST(LuaBrushTest, IgnoresCommentsAndQuotedText)
{
    EXPECT_FALSE(LuaBrush::IsBrushScript("-- running_lua_brush()\r\nprint(1)"));
    EXPECT_FALSE(LuaBrush::IsBrushScript("--[==[\n]] running_lua_brush()\n]==]"));
    EXPECT_FALSE(LuaBrush::IsBrushScript("print([=[running_lua_brush()]=])"));
    constexpr auto escapedQuotes = R"lua(print("a \" running_lua_brush()", 'b \' running_lua_brush()'))lua";
    EXPECT_FALSE(LuaBrush::IsBrushScript(escapedQuotes));
    EXPECT_FALSE(LuaBrush::IsBrushScript("print('normal')"));
}

TEST(LuaBrushTest, IgnoresUnrelatedNamesAndDefinitions)
{
    EXPECT_FALSE(LuaBrush::IsBrushScript("my_running_lua_brush()"));
    EXPECT_FALSE(LuaBrush::IsBrushScript("running_lua_brush_extra()"));
    EXPECT_FALSE(LuaBrush::IsBrushScript("tools.running_lua_brush()"));
    EXPECT_FALSE(LuaBrush::IsBrushScript("tools:running_lua_brush()"));
    EXPECT_FALSE(LuaBrush::IsBrushScript("local function running_lua_brush() end"));
}
