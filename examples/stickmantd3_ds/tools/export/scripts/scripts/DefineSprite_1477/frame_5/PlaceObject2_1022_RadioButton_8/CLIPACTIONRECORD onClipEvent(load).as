onClipEvent(load){
   function __f_click(eventObj)
   {
      _global.infiniteday = false;
      _global.blitz = true;
      _global.startat = false;
      this._parent.blitztype._y = -80;
      this._parent.blitzspeed._y = -50;
      this._parent.blitztext._y = -80;
      this._parent.startattext._y = 9999;
      this._parent.daynum._y = 9999;
      this._parent.infinitedaytext._y = 9999;
      this._parent.swords._y = 9999;
      this._parent.gunners._y = 9999;
      this._parent.jeeps._y = 9999;
      this._parent.term._y = 9999;
      this._parent.jets._y = 9999;
      this._parent.apaches._y = 9999;
      this._parent.tanks._y = 9999;
      this._parent.mechs._y = 9999;
      _root.select.start();
   }
   this.addEventListener("click",__f_click);
}
