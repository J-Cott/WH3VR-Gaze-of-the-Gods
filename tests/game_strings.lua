-- The game replaces some of Lua's string functions. Its find looks for plain
-- text only, and more than two arguments stop the script engine for good, past
-- any pcall. That froze the campaign map in the headset. The tests keep the
-- original for themselves as string.find_lua.
string.find_lua=string.find
function string.find(...)
    if select("#",...)~=2 then
        io.stderr:write(debug.traceback("string.find with "..select("#",...).." arguments freezes the game").."\n")
        os.exit(3)
    end
    local text,part=...
    return string.find_lua(text,part,1,true)
end
