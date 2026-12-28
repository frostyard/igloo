man_config = configuration_data()
man_config.set('app_id', app_id)
man_config.set('app_binary', app_binary)
man_config.set('app_name', app_is_snow_terminal ? 'Terminal' : 'Ptyxis')
man_page = configure_file(
          input: 'ptyxis.1.in',
         output: '@0@.1'.format(app_binary),
  configuration: man_config,
)
install_man(man_page)
