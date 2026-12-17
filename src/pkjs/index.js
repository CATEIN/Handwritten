var Clay = require('@rebble/clay');
var clayConfig = require('./config');
var customClay = require('./custom-clay');

// Clay registers its own handlers for opening and closing the settings page.
new Clay(clayConfig, customClay);
