i = 2;
while(i < _global.minigamenum + 1)
{
   this["mini" + i].gotoAndStop(_root.minigames[i]);
   i++;
}
