onClipEvent(load){
   function __f_change(eventObj)
   {
      _global.blitztype = this.selectedItem.label;
      trace(_global.blitztype);
      _root.select.start();
   }
   this.addEventListener("change",__f_change);
}
