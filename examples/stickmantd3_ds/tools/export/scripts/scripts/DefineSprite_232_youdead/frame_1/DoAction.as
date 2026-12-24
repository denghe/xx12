this.score = _global.score;
this.scoretype = _global.scoretype;
if(_global.gametype == 3)
{
   _global.score = _global.spartanskilled;
   trace(_global.score);
}
if(_global.cheated == false and _global.gametype != 1 and _global.gametype != 6)
{
   _root.kongregateScores.setMode(_global.gametypelabel + _global.diff);
   _root.kongregateScores.submit(_global.score);
   trace(_global.gametype);
}
if(_global.gametype == 3)
{
}
