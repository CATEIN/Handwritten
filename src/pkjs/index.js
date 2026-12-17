var Clay = require('@rebble/clay');
var clayConfig = require('./config');

// Clay registers its own handlers for opening and closing the settings page.
new Clay(clayConfig);
