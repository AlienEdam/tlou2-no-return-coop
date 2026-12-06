// Retail ranges used to isolate upgrade state and present the item-specific model.
inline constexpr std::array Pins{
    Pin{"Weapon instance or profile upgrade-mask selection",0x1163890,0x11c,0xf3ca621e717d2e7dULL},
    Pin{"Retail owner profile lookup",0xd8e260,0xf0,0x3a45cec20b0bbbc8ULL},
    Pin{"Stock absent instance applies to an existing profile",0x42ed7c,0x28,0xc048e4ffc8da0d45ULL},
    Pin{"Stock absent instance removes from an existing profile",0x42ef3a,0x30,0x1faa429d0f8a3c9bULL},
    Pin{"Stock bundle definition for active difficulty",0x1f31710,0x377,0xdd6c499f1a285171ULL},
    Pin{"Weapon-add instance bundle mask and levels",0x1164722,0x2c,0xfb6ee92f08745d55ULL},
    Pin{"Weapon-remove instance bundle mask and levels",0x116844a,0x46,0xd88003d21f8f1e1dULL},
    Pin{"Weapon stat levels apply",0x1f2fde0,0x92,0xc1e7e5f83433ef1cULL},
    Pin{"Weapon stat levels remove",0x1f31e50,0x98,0x0e502b971dec185fULL},
    Pin{"Stock bundle mask order",0x1f30dd3,0x60,0xc7ff2d8a1b642a55ULL},
    Pin{"Upgrade mask used by joint and shader rendering",0x1167b75,0xd9,0xc8aa9d36a025a9fdULL},
    Pin{"Inventory item ID and handle lookup",0xab6d20,0x51,0xfbe3819a3fce5180ULL},
};
