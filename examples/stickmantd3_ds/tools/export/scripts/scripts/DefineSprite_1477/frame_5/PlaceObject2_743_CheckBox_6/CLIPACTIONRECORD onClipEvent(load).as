onClipEvent(load){
   function __f_click(eventObj)
   {
      _global.fisty = this.selected;
      trace(_global.fisty);
      _root.select.start();
   }
   this.addEventListener("click",__f_click);
}
