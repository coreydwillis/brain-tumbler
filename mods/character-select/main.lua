-- name: Character Select
-- description: Built-in playable character selector for multiplayer (inspired by sm64coopdx Character Select)

local BUILTIN_CHARACTERS = {
    { id = 0, name = "Razputin Aquato", short = "raz" },
    { id = 1, name = "Lili Zanotto",    short = "lili" },
    { id = 2, name = "Dogen Boole",     short = "dogen" },
    { id = 3, name = "Sasha Nein",      short = "sasha" },
    { id = 4, name = "Milla Vodello",   short = "milla" },
    { id = 5, name = "Ford Cruller",    short = "ford" },
    { id = 6, name = "Coach Oleander",  short = "oleander" },
    { id = 7, name = "Boyd Cooper",     short = "boyd" },
}

local function on_char_command(msg)
    local query = string.lower(msg or "")
    for _, char in ipairs(BUILTIN_CHARACTERS) do
        if query == char.short then
            if psy_set_character(char.short) then
                psy_chat_local("Switched character to " .. char.name .. "!")
            end
            return true
        end
    end

    psy_chat_local("Usage: /char <raz|lili|dogen|sasha|milla|ford|oleander|boyd>")
    return true
end

hook_chat_command("char", "Switch your playable Psychonauts character", on_char_command)
