onClipEvent(load){
   function __f_click(eventObj)
   {
      _global.sandboxgodmode = this.selected;
      trace(_global.sandboxgodmode);
      _root.select.start();
   }
   this.addEventListener("click",__f_click);
}
