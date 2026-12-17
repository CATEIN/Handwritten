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
      },
      {
        type: 'select',
        messageKey: 'Care',
        label: 'Handwriting',
        defaultValue: '2',
        options: [
          { label: 'Neat', value: '0' },
          { label: 'Casual', value: '1' },
          { label: 'Sloppy', value: '2' },
          { label: 'Doctor\'s scrawl', value: '3' },
          { label: 'Random', value: '4' }
        ]
      },
      {
        type: 'checkboxgroup',
        messageKey: 'Styles',
        label: 'Random picks from',
        description: 'A new style every hour, and whenever the time is rewritten.',
        defaultValue: [true, true, true, true],
        options: ['Neat', 'Casual', 'Sloppy', 'Doctor\'s scrawl']
      },
      {
        type: 'toggle',
        messageKey: 'Erase',
        label: 'Erase old words',
        description: 'Rub words out before writing new ones.',
        defaultValue: true
      },
      {
        type: 'toggle',
        messageKey: 'DoubleFlick',
        label: 'Double wrist flick',
        description: 'Flick your wrist twice to write the time again in new handwriting.',
        defaultValue: true
      }
    ]
  },
  {
    type: 'submit',
    defaultValue: 'Save'
  }
];
