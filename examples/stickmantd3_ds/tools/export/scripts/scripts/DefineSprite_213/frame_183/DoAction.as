if(_global.gametype == 5)
{
   if(this._parent._name == _global.lastman and _global.dead == false)
   {
      _global.youwin();
      _global.score = Math.floor(_global.musichits / _global.musicshots * 100) + "%";
      _global.scoretype = "Hit Percentage";
   }
   removeMovieClip(this._parent);
}
else if(_root._currentframe == 3)
{
   _global.sword2reset(this._parent._name);
}
else
{
   _global.swordreset(this._parent._name);
}
