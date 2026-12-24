onClipEvent(load){
   function __f_click(eventObj)
   {
      _global.infiniteday = true;
      _global.startat = false;
      _global.blitz = false;
      this._parent.infinitedaytext._y = -79;
      this._parent.swords._y = -80.7;
      this._parent.gunners._y = -80.7;
      this._parent.jeeps._y = -55.6;
      this._parent.terms._y = -55.6;
      this._parent.jets._y = -30.6;
      this._parent.apaches._y = -30.6;
      this._parent.tanks._y = -5.7;
      this._parent.mechs._y = -5.7;
      this._parent.startattext._y = 9999;
      this._parent.daynum._y = 9999;
      this._parent.blitztype._y = 9999;
      this._parent.blitzspeed._y = 9999;
      this._parent.blitztext._y = 9999;
      _root.select.start();
   }
   this.addEventListener("click",__f_click);
}
