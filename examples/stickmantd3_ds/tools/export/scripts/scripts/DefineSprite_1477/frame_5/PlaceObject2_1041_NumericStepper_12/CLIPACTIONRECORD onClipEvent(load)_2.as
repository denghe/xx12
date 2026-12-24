onClipEvent(load){
   function __f_change(eventObj)
   {
      _global.blitzwait = this.data;
      _root.select.start();
   }
   this.addEventListener("change",__f_change);
}
