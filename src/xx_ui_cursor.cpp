#include "xx_gamebase.h"

namespace xx {

    void GameBase::InitDefaultCursors() {
        // One atlas, with a transparent gutter around each cursor. Anchors mark the hot spots.
        constexpr int side = 24, width = side * 4;
        static constexpr char atlas[][width + 1] = {
            "                        " "                        " "                        " "                        ",
            " ##                     " "        ###             " "          ####          " "           ##           ",
            " #o#                    " "       #ooo#            " "          #oo#          " "          #oo#          ",
            " #oo#                   " "       #ooo#            " "          #oo#          " "         #oooo#         ",
            " #ooo#                  " "       #ooo#            " "          #oo#          " "        #oooooo#        ",
            " #oooo#                 " "       #ooo#            " "          #oo#          " "       ###oooo###       ",
            " #ooooo#                " "       #ooo####         " "          #oo#          " "         #oooo#         ",
            " #oooooo#               " "       #ooo#ooo###      " "          ####          " "     #   #oooo#   #     ",
            " #ooooooo#              " "       #ooo#ooo#oo##    " "                        " "    ##   #oooo#   ##    ",
            " #oooooooo#             " "    ## #ooo#ooo#oo#o#   " "                        " "   #o#####oooo#####o#   ",
            " #ooooooooo#            " "   #oo##ooo#ooo#oo#o#   " " #######        ####### " "  #oooooooooooooooooo#  ",
            " #oooooooooo#           " "   #ooo#oooooooooooo#   " " #ooooo#        #ooooo# " " #oooooooooooooooooooo# ",
            " #ooooooooooo#          " "    #ooooooooooooooo#   " " #ooooo#        #ooooo# " " #oooooooooooooooooooo# ",
            " #oooooooooooo#         " "    #ooooooooooooooo#   " " #######        ####### " "  #oooooooooooooooooo#  ",
            " #ooooooooooooo#        " "     #oooooooooooooo#   " "                        " "   #o#####oooo#####o#   ",
            " #ooooo#oo######        " "     #ooooooooooooo#    " "                        " "    ##   #oooo#   ##    ",
            " #oooo# #oo#            " "      #oooooooooooo#    " "          ####          " "     #   #oooo#   #     ",
            " #ooo#  #oo#            " "      #ooooooooooo#     " "          #oo#          " "         #oooo#         ",
            " #oo#    #oo#           " "       #oooooooooo#     " "          #oo#          " "       ###oooo###       ",
            " #o#     #oo#           " "        #oooooooo#      " "          #oo#          " "        #oooooo#        ",
            " ##       #oo#          " "        #oooooooo#      " "          #oo#          " "         #oooo#         ",
            "          #oo#          " "        #oooooooo#      " "          #oo#          " "          #oo#          ",
            "           ##           " "        ##########      " "          ####          " "           ##           ",
            "                        " "                        " "                        " "                        ",
        };
        static_assert(std::size(atlas) == side);
        std::array<RGBA8, width * side> pixels{};
        for (int y = 0; y < side; ++y) {
            for (int x = 0; x < width; ++x) {
                if (atlas[y][x] == '#') pixels[y * width + x] = RGBA8_Black;
                if (atlas[y][x] == 'o') pixels[y * width + x] = RGBA8_White;
            }
        }
        auto tex = MakeShared<Texture>(xx::LoadTexture(pixels.data(), width, side, TextureFormat::RGBA8));
        uiCursor_arrow = Frame(tex, 0, 0, side, side, XY{ 1, 1 } / side);
        uiCursor_hand = Frame(tex, side, 0, side, side, XY{ 9, 1 } / side);
        uiCursor_crosshair = Frame(tex, side * 2, 0, side, side);
        uiCursor_move = Frame(tex, side * 3, 0, side, side);
    }
}
