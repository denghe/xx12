onClipEvent(load){
   function __f_change(eventObj)
   {
      _root.wall2.gotoAndStop(this.value);
      _global.walllvl = this.value;
      _global.maxhealth = _global.walllvl * 100;
      _global.health = _global.maxhealth;
      _root.select.start();
   }
   this.addEventListener("change",__f_change);
}
