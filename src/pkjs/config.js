module.exports = [
  {
    type: 'heading',
    defaultValue: 'Handwritten'
  },
  {
    type: 'section',
    items: [
      {
        type: 'toggle',
        messageKey: 'Inverted',
        label: 'White background',
        defaultValue: false
      }
    ]
  },
  {
    type: 'submit',
    defaultValue: 'Save'
  }
];
