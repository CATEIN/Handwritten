// Runs inside the settings page: the list of styles only matters for Random.
module.exports = function() {
  var clay = this;
  clay.on(clay.EVENTS.AFTER_BUILD, function() {
    var care = clay.getItemByMessageKey('Care');
    var styles = clay.getItemByMessageKey('Styles');
    function update() {
      if (care.get() === '4') {
        styles.show();
      } else {
        styles.hide();
      }
    }
    care.on('change', update);
    update();
  });
};
